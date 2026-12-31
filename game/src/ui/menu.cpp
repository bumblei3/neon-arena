// menu.cpp - Menu system
#include "gameplay/overclock_text.h"
#include "world/map_picks.h"
#include "gameplay/unlocks.h"
#include <cctype>
#include <cmath>
#include "core/game.h"
#include "ui/menu_system.h"
#include "ui/splash.h"
#include <algorithm>

void Game::updateMenu(float dt) {
    stateTimer += dt;
    if (splashT > 0.0f) splashT = std::max(0.0f, splashT - dt);
}

#ifndef NEON_VERSION
#define NEON_VERSION "dev"  // set from VERSION by CMakeLists.txt
#endif

// The title card at start-up (ui/splash.h): a dark band over the menu's
// orbiting arena with the title, a line and the subtitle in it.
void Game::renderSplash() {
    const float t = Splash::SECONDS - splashT;
    renderer_->beginFrame();
    renderer_->clear(0.02f, 0.02f, 0.05f, 1.0f);
    // The menu's backdrop, same orbit, so the band shuts onto the menu.
    float ang = gameTime * 0.16f;
    Vec3 eye(cosf(ang) * 20.0f, 5.0f + sinf(gameTime * 0.35f) * 1.2f, sinf(ang) * 20.0f);
    Mat4 view = Mat4::lookAt(eye, Vec3(0, 1.0f, 0), Vec3(0, 1, 0));
    float aspect = (float)renderer_->getWidth() / renderer_->getHeight();
    renderer_->setView(view);
    renderer_->setProjection(Mat4::perspective(1.1f, aspect, 0.1f, 200.0f));
    renderer_->setViewPos(eye);
    renderArena();
    renderer_->endFrame();
    renderer_->beginOverlay();

    auto quad = [&](float x0, float y0, float x1, float y1, Vec3 c) {
        Vertex box[] = {
            Vertex(Vec3(x0, y0, 0), c), Vertex(Vec3(x1, y0, 0), c),
            Vertex(Vec3(x1, y1, 0), c), Vertex(Vec3(x0, y1, 0), c),
        };
        renderer_->drawQuad(box);
    };
    const Vec3 band(0.01f, 0.02f, 0.06f);
    auto fade = [&](Vec3 c, float a) { return band + (c - band) * a; };  // no alpha: towards the band
    const float h = Splash::bandHalf(t);
    if (h > 0.001f) {
        const float W = 4.0f;  // past both screen edges at any aspect
        quad(-W, -h - 0.012f, W, h + 0.012f, Vec3(0.0f, 0.55f, 0.62f));
        quad(-W, -h, W, h, band);
    }
    const float a = Splash::titleAlpha(t);
    if (a > 0.0f) {
        menuText_.drawTextCentered("NEON ARENA", -0.01f - 0.010f, 2.1f, fade(Vec3(0.0f, 0.10f, 0.14f), a));
        menuText_.drawTextCentered("NEON ARENA", -0.01f, 2.1f, fade(Vec3(0.25f, 0.95f, 1.0f), a));
    }
    const float w = 0.62f * Splash::lineWidth(t);
    if (w > 0.0f) quad(-w, -0.045f, w, -0.037f, fade(Vec3(0.0f, 0.75f, 0.85f), Splash::lineWidth(t)));
    const float sa = Splash::subtitleAlpha(t);
    if (sa > 0.0f) {
        menuText_.drawTextCentered(tr("WAVE SURVIVAL", "WELLENÜBERLEBEN"), -0.135f, 0.8f, fade(Vec3(0.55f, 0.62f, 0.75f), sa));
        menuText_.drawTextCentered("V" NEON_VERSION, -0.2f, 0.5f, fade(Vec3(0.35f, 0.4f, 0.5f), sa));
    }
    present();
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
    // The panel grows downward with the item count (8 items, 9 with a
    // savegame; the old fixed layout fitted 7, so the last ones ran into
    // the footer).
    const float itemStep = 0.062f;
    const float lastItemY = 0.14f - ((int)menuItems.size() - 1) * itemStep;
    const float footerY = lastItemY - 0.035f;
    const float panelBottom = footerY - 0.19f;
    quad(-0.455f, panelBottom - 0.015f, 0.455f, 0.535f, borderColor);
    quad(-0.44f, panelBottom, 0.44f, 0.52f, Vec3(0.01f, 0.02f, 0.06f));

    // Title (inside the panel; scale 1.35 keeps it narrower than the box).
    // Drop shadow first, then the bright face.
    menuText_.drawTextCentered("NEON ARENA", 0.33f - 0.008f, 1.35f, Vec3(0.0f, 0.10f, 0.14f));
    menuText_.drawTextCentered("NEON ARENA", 0.33f, 1.35f, Vec3(0.25f, 0.95f, 1.0f));
    menuText_.drawTextCentered(tr("WAVE SURVIVAL", "WELLENÜBERLEBEN"), 0.245f, 0.8f, Vec3(0.55f, 0.62f, 0.75f));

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
        float yPos = 0.14f - i * itemStep;  // text baseline
        bool selected = (i == menuSelection);
        Vec3 itemColor = selected ?
            Vec3(0.25f, 1.0f, 0.85f) : Vec3(0.55f, 0.58f, 0.62f);

        if (selected) {
            Vec3 barColor(0.0f, 0.20f + 0.06f * pulse, 0.19f + 0.05f * pulse);
            quad(-0.405f, yPos - 0.010f, 0.405f, yPos + 0.058f, barColor);
            float cursorX = -0.395f + sinf(gameTime * 6.0f) * 0.006f;
            menuText_.drawText(">", cursorX, yPos, 1.1f, Vec3(0.2f, 1.0f, 0.85f));
        }
        menuText_.drawText(menuItems[i], -0.34f, yPos, selected ? 1.0f : 0.9f, itemColor);
    }
    if (!mapStatus.empty())  // last map load failed
        menuText_.drawTextCentered(mapStatus, panelBottom - 0.07f, 0.5f, Vec3(1.0f, 0.35f, 0.3f));

    // Controls: short lines that fit the panel (max ~28 chars at scale 0.5),
    // set off by a divider so they read as a footer block
    Vertex ctrlDivider[] = {
        Vertex(Vec3(-0.36f, footerY, 0), Vec3(0.0f, 0.35f, 0.4f)),
        Vertex(Vec3(0.36f, footerY, 0), Vec3(0.0f, 0.35f, 0.4f)),
    };
    renderer_->drawLineLoop(ctrlDivider, 2, Vec3(0.0f, 0.35f, 0.4f));
    const Vec3 ctrlColor(0.55f, 0.6f, 0.72f);
    menuText_.drawTextCentered("ARENA: RAIL / LG / PLASMA", footerY - 0.045f, 0.5f, ctrlColor);
    menuText_.drawTextCentered(tr("GHOST: SNIPER + CLOAK", "GHOST: SNIPER + TARNUNG"), footerY - 0.095f, 0.5f, ctrlColor);
    menuText_.drawTextCentered(padHints ? std::string(tr("STICKS MOVE+AIM / ", "STICKS LAUFEN+ZIELEN / ")) + padLabel(PadCombat::FIRE) + tr(" FIRE", " FEUER")
                                        : tr("WASD+MOUSE AIM / LMB FIRE", "WASD+MAUS ZIELEN / LMB FEUER"), footerY - 0.145f, 0.5f, ctrlColor);

    present();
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
    renderShockRings(*this);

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

    menuText_.drawTextCentered(tr("PAUSED", "PAUSIERT"), 0.11f, 1.5f, Vec3(0.0f, 0.8f, 1.0f));
    Vertex divider[] = {
        Vertex(Vec3(-0.26f, 0.045f, 0), Vec3(0.0f, 0.5f, 0.55f)),
        Vertex(Vec3(0.26f, 0.045f, 0), Vec3(0.0f, 0.5f, 0.55f)),
    };
    renderer_->drawLineLoop(divider, 2, Vec3(0.0f, 0.5f, 0.55f));
    menuText_.drawTextCentered(hint("ESC: RESUME", "ESC: WEITER", "START: RESUME", "START: WEITER"), -0.02f, 0.75f, Vec3(0.55f, 0.6f, 0.72f));
    menuText_.drawTextCentered(hint("Q: QUIT TO MENU", "Q: ZUM MENÜ", "Y: QUIT TO MENU", "Y: ZUM MENÜ"), -0.11f, 0.75f, Vec3(0.55f, 0.6f, 0.72f));

    present();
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
    quad(-0.455f, -0.62f, 0.455f, 0.77f, borderColor);
    quad(-0.44f, -0.605f, 0.44f, 0.755f, Vec3(0.01f, 0.02f, 0.06f));

    // Title (inside the panel; drop shadow + bright face like the main menu)
    const char* title = bindingPage ? tr("KEY BINDINGS", "TASTENBELEGUNG") : tr("OPTIONS", "OPTIONEN");
    const float titleScale = fminf(1.35f, 1.35f * 0.84f / menuText_.getTextWidth(title, 1.35f));
    menuText_.drawTextCentered(title, 0.635f - 0.008f, titleScale, Vec3(0.0f, 0.10f, 0.14f));
    menuText_.drawTextCentered(title, 0.635f, titleScale, Vec3(0.25f, 0.95f, 1.0f));
    Vertex divider[] = {
        Vertex(Vec3(-0.36f, 0.61f, 0), Vec3(0.0f, 0.5f, 0.55f)),
        Vertex(Vec3(0.36f, 0.61f, 0), Vec3(0.0f, 0.5f, 0.55f)),
    };
    renderer_->drawLineLoop(divider, 2, Vec3(0.0f, 0.5f, 0.55f));

    // Key-bindings sub-page (single column; widths measured so both
    // the TTF atlas and the bitmap fallback stay collision-free).
    if (bindingPage) {
        Vec3 selC(0.0f, 1.0f, 0.8f), normC(0.5f, 0.5f, 0.5f);
        static const char* const bindNamesEn[BIND_COUNT] = {
            "MOVE FWD", "MOVE BACK", "MOVE LEFT", "MOVE RIGHT",
            "WEAPON 1", "WEAPON 2", "WEAPON 3",
            "SCAN", "EMP", "NUKE", "CLOAK", "BLAST", "SLOW", "SHIELD"
        };
        static const char* const bindNamesDe[BIND_COUNT] = {
            "VORWÄRTS", "RÜCKWÄRTS", "LINKS", "RECHTS",
            "WAFFE 1", "WAFFE 2", "WAFFE 3",
            "SCAN", "EMP", "ATOMSCHLAG", "TARNUNG", "EXPLOSION", "ZEITLUPE", "SCHILD"
        };
        // Order: PadCombat::Slot.
        static const char* const padNamesEn[PadCombat::SLOT_COUNT] = {
            "FIRE", "FIRE 2", "ADS / LIGHTNING", "JUMP", "PREV WEAPON", "NEXT WEAPON", "SPRINT", "CROUCH",
            "BLAST / SCAN", "SLOW / EMP", "SHIELD / NUKE", "CLOAK (GHOST)"
        };
        static const char* const padNamesDe[PadCombat::SLOT_COUNT] = {
            "FEUER", "FEUER 2", "ZOOM / BLITZ", "SPRUNG", "WAFFE ZURÜCK", "WAFFE VOR", "SPRINT", "DUCKEN",
            "EXPLOSION / SCAN", "ZEITLUPE / EMP", "SCHILD / ATOM", "TARNUNG (GHOST)"
        };
        // The two lists, the open one lit.
        const auto tab = [&](const char* name, float x, bool open) {
            menuText_.drawText(name, x - menuText_.getTextWidth(name, 0.8f) * 0.5f, 0.47f, 0.8f, open ? selC : normC);
        };
        tab(tr("KEYBOARD", "TASTATUR"), -0.2f, !bindingPad);
        tab("GAMEPAD", 0.2f, bindingPad);
        const char* const* bindNames = bindingPad ? (german ? padNamesDe : padNamesEn)
                                                  : (german ? bindNamesDe : bindNamesEn);
        for (int i = 0; i < bindingRows(); i++) {
            float y = 0.30f - i * 0.062f;
            Vec3 c = (i == bindingSelection) ? selC : normC;
            std::string label = std::string(bindNames[i]) + ": ";
            menuText_.drawText(label, -0.42f, y, 0.65f, c);
            std::string val = (bindingCapture == i)
                                  ? std::string(bindingPad ? tr("PRESS A BUTTON", "TASTE DRÜCKEN") : tr("PRESS...", "DRÜCKEN..."))
                                  : bindingPad ? PadCombat::longLabel(padBinds.b[i], german)
                                               : std::string(SDL_GetScancodeName(binds[i]));
            float vx = -0.42f + menuText_.getTextWidth(label, 0.65f) + 0.015f;
            const float room = 0.425f - vx;  // to the frame
            menuText_.drawText(val, vx, y, fminf(0.65f, 0.65f * room / menuText_.getTextWidth(val, 0.65f)), c);
        }
        // A keyboard key has to come from the keyboard, a button from the pad.
        const std::string foot =
            bindingCapture >= 0
                ? (bindingPad ? hint("ESC: CANCEL", "ESC: ABBRECHEN", "START: CANCEL", "START: ABBRECHEN")
                              : hint("ESC: CANCEL", "ESC: ABBRECHEN", "PRESS A KEY   B: CANCEL", "TASTE DRÜCKEN   B: ABBRECHEN"))
                : hint("ENTER REBIND  0 RESET  ESC BACK", "ENTER BELEGEN  0 RESET  ESC ZURÜCK",
                       "A: REBIND   Y: RESET   B: BACK", "A: BELEGEN   Y: RESET   B: ZURÜCK");
        menuText_.drawTextCentered(hint("LEFT/RIGHT: KEYBOARD OR GAMEPAD", "LINKS/RECHTS: TASTATUR ODER GAMEPAD",
                                        "LEFT/RIGHT: KEYBOARD OR GAMEPAD", "LINKS/RECHTS: TASTATUR ODER GAMEPAD"), 0.40f, 0.45f, Vec3(0.45f, 0.5f, 0.6f));
        menuText_.drawTextCentered(foot, -0.575f, 0.5f, Vec3(0.45f, 0.5f, 0.6f));
        present();
        return;
    }

    // Options items
    Vec3 selColor(0.0f, 1.0f, 0.8f);
    Vec3 normColor(0.5f, 0.5f, 0.5f);
    // Value column starts after the (possibly long DE) label instead
    // of at a fixed x, so labels never strike through bars/values.
    auto valX = [&](const char* label) {
        float wx = -0.40f + menuText_.getTextWidth(label, 1.0f) + 0.11f;
        return wx < 0.14f ? 0.14f : wx;
    };
    // Text values: as valX, but pulled left so a long value (NORMAL)
    // still ends inside the panel.
    auto valXText = [&](const char* label, const char* value) {
        const float right = 0.42f - menuText_.getTextWidth(value, 1.0f);
        const float x = valX(label);
        return x > right ? right : x;
    };

    // Sensitivity. Value bars sit at mid-glyph height (label y + 0.047;
    // y is the text baseline): they used to hang 0.03 below it, on the
    // next row.
    Vec3 sensColor = (menuSelection == 0) ? selColor : normColor;
    menuText_.drawText(tr("SENSITIVITY: ", "EMPFINDLICHK.: "), -0.40f, 0.51f, 1.0f, sensColor);
    // Show value bar
    float sensPct = mouseSensitivity / 0.005f;
    float sensX = valX(tr("SENSITIVITY: ", "EMPFINDLICHK.: "));
    Vertex sensBar[] = {
        Vertex(Vec3(sensX, 0.557f, 0), sensColor),
        Vertex(Vec3(sensX + sensPct * (0.40f - sensX), 0.557f, 0), sensColor),
    };
    renderer_->drawLineLoop(sensBar, 2, sensColor);

    // Bloom intensity (value bar like sensitivity; LEFT/RIGHT adjusts)
    Vec3 bloomColor = (menuSelection == 1) ? selColor : normColor;
    menuText_.drawText("BLOOM: ", -0.40f, 0.45f, 1.0f, bloomColor);
    float bloomPct = bloomIntensity / 2.0f;
    float bloomX = valX("BLOOM: ");
    Vertex bloomBar[] = {
        Vertex(Vec3(bloomX, 0.497f, 0), bloomColor),
        Vertex(Vec3(bloomX + bloomPct * (0.40f - bloomX), 0.497f, 0), bloomColor),
    };
    renderer_->drawLineLoop(bloomBar, 2, bloomColor);

    // SFX volume (AudioManager SFX category)
    Vec3 sfxColor = (menuSelection == 2) ? selColor : normColor;
    menuText_.drawText("SFX: ", -0.40f, 0.39f, 1.0f, sfxColor);
    float sfxX = valX("SFX: ");
    Vertex sfxBar[] = {
        Vertex(Vec3(sfxX, 0.437f, 0), sfxColor),
        Vertex(Vec3(sfxX + sfxVolume * (0.40f - sfxX), 0.437f, 0), sfxColor),
    };
    renderer_->drawLineLoop(sfxBar, 2, sfxColor);

    // Music volume (MusicGenerator master level)
    Vec3 musicColor = (menuSelection == 3) ? selColor : normColor;
    menuText_.drawText(tr("MUSIC: ", "MUSIK: "), -0.40f, 0.33f, 1.0f, musicColor);
    float musicX = valX(tr("MUSIC: ", "MUSIK: "));
    Vertex musicBar[] = {
        Vertex(Vec3(musicX, 0.377f, 0), musicColor),
        Vertex(Vec3(musicX + musicVolume * (0.40f - musicX), 0.377f, 0), musicColor),
    };
    renderer_->drawLineLoop(musicBar, 2, musicColor);

    // Field of view scale (80-150% of the hip/ADS base FOV)
    Vec3 fovColor = (menuSelection == 4) ? selColor : normColor;
    menuText_.drawText("FOV: ", -0.40f, 0.27f, 1.0f, fovColor);
    float fovPct = (fovScale - 0.8f) / 0.7f;
    float fovX = valX("FOV: ");
    Vertex fovBar[] = {
        Vertex(Vec3(fovX, 0.317f, 0), fovColor),
        Vertex(Vec3(fovX + fovPct * (0.40f - fovX), 0.317f, 0), fovColor),
    };
    renderer_->drawLineLoop(fovBar, 2, fovColor);

    // Invert mouse/pad Y look
    Vec3 invColor = (menuSelection == 5) ? selColor : normColor;
    menuText_.drawText(tr("INVERT Y: ", "Y UMKEHREN: "), -0.40f, 0.21f, 1.0f, invColor);
    menuText_.drawText(invertY ? tr("ON", "AN") : tr("OFF", "AUS"), valX(tr("INVERT Y: ", "Y UMKEHREN: ")), 0.21f, 1.0f, invColor);

    // Scope (Ghost sniper, Arena railgun): hold RMB or toggle on click
    Vec3 adsColor = (menuSelection == 6) ? selColor : normColor;
    menuText_.drawText(tr("ADS MODE: ", "ADS MODUS: "), -0.40f, 0.15f, 1.0f, adsColor);
    menuText_.drawText(adsToggle ? tr("TOGGLE", "KLICK") : tr("HOLD", "HALT"), valX(tr("ADS MODE: ", "ADS MODUS: ")), 0.15f, 1.0f, adsColor);

    // Gamepad stick deadzone (raw SDL axis units)
    Vec3 padDeadColor = (menuSelection == 7) ? selColor : normColor;
    menuText_.drawText(tr("PAD DEADZONE: ", "PAD TOTZONE: "), -0.40f, 0.09f, 1.0f, padDeadColor);
    float padDeadPct = (float)padDeadzone / 16000.0f;
    float padDeadX = valX(tr("PAD DEADZONE: ", "PAD TOTZONE: "));
    Vertex padDeadBar[] = {
        Vertex(Vec3(padDeadX, 0.137f, 0), padDeadColor),
        Vertex(Vec3(padDeadX + padDeadPct * (0.40f - padDeadX), 0.137f, 0), padDeadColor),
    };
    renderer_->drawLineLoop(padDeadBar, 2, padDeadColor);

    // Gamepad look sensitivity multiplier
    Vec3 padLookColor = (menuSelection == 8) ? selColor : normColor;
    menuText_.drawText(tr("PAD LOOK: ", "PAD-BLICK: "), -0.40f, 0.03f, 1.0f, padLookColor);
    float padLookPct = (padLookScale - 0.3f) / 2.7f;
    float padLookX = valX(tr("PAD LOOK: ", "PAD-BLICK: "));
    Vertex padLookBar[] = {
        Vertex(Vec3(padLookX, 0.077f, 0), padLookColor),
        Vertex(Vec3(padLookX + padLookPct * (0.40f - padLookX), 0.077f, 0), padLookColor),
    };
    renderer_->drawLineLoop(padLookBar, 2, padLookColor);

    // Menu language (DE strings may use Ä Ö Ü: both fonts have them,
    // ui/glyph_text.h)
    Vec3 langColor = (menuSelection == 9) ? selColor : normColor;
    menuText_.drawText(tr("LANGUAGE: ", "SPRACHE: "), -0.40f, -0.03f, 1.0f, langColor);
    menuText_.drawText(german ? "DE" : "EN", valX(tr("LANGUAGE: ", "SPRACHE: ")), -0.03f, 1.0f, langColor);

    // Fullscreen (same as F11 / Alt+Enter; borderless desktop fullscreen)
    Vec3 fsColor = (menuSelection == OPT_FULLSCREEN) ? selColor : normColor;
    menuText_.drawText(tr("FULLSCREEN: ", "VOLLBILD: "), -0.40f, -0.09f, 1.0f, fsColor);
    menuText_.drawText(fullscreen ? tr("ON", "AN") : tr("OFF", "AUS"), valX(tr("FULLSCREEN: ", "VOLLBILD: ")), -0.09f, 1.0f, fsColor);

    // FPS cap (AUTO = monitor refresh rate; frame_pacing.h)
    Vec3 capColor = (menuSelection == OPT_FPS_CAP) ? selColor : normColor;
    menuText_.drawText(tr("FPS CAP: ", "FPS-LIMIT: "), -0.40f, -0.15f, 1.0f, capColor);
    std::string capText = fpsCap ? std::to_string(fpsCap) : std::string("AUTO");
    menuText_.drawText(capText, valX(tr("FPS CAP: ", "FPS-LIMIT: ")), -0.15f, 1.0f, capColor);

    // Difficulty (EASY = the game as it always played; difficulty.h)
    Vec3 diffColor = (menuSelection == OPT_DIFFICULTY) ? selColor : normColor;
    menuText_.drawText(tr("DIFFICULTY: ", "STUFE: "), -0.40f, -0.21f, 1.0f, diffColor);
    const char* diffName = difficultyName(difficultyFromInt(difficulty), german);
    menuText_.drawText(diffName, valXText(tr("DIFFICULTY: ", "STUFE: "), diffName), -0.21f, 1.0f, diffColor);

    // Effects (hit_feel.h): REDUCED takes out shake and weakens flashes
    Vec3 fxColor = (menuSelection == OPT_EFFECTS) ? selColor : normColor;
    const char* fxName = reducedEffects ? tr("REDUCED", "WENIGER") : tr("FULL", "VOLL");
    menuText_.drawText(tr("EFFECTS: ", "EFFEKTE: "), -0.40f, -0.27f, 1.0f, fxColor);
    menuText_.drawText(fxName, valXText(tr("EFFECTS: ", "EFFEKTE: "), fxName), -0.27f, 1.0f, fxColor);

    // Color aid (color_aid.h): for a red or green weakness; shows at once
    Vec3 aidColor = (menuSelection == OPT_COLOR_AID) ? selColor : normColor;
    const char* aidName = ColorAid::name(colorAid, german);
    menuText_.drawText(tr("COLOR AID: ", "FARBHILFE: "), -0.40f, -0.33f, 1.0f, aidColor);
    menuText_.drawText(aidName, valXText(tr("COLOR AID: ", "FARBHILFE: "), aidName), -0.33f, 1.0f, aidColor);

    // HUD size: the corners of the play view at 130 %
    Vec3 hudColor = (menuSelection == OPT_HUD_SIZE) ? selColor : normColor;
    const char* hudName = largeHud ? tr("LARGE", "GROSS") : "NORMAL";
    menuText_.drawText(tr("HUD SIZE: ", "ANZEIGE: "), -0.40f, -0.39f, 1.0f, hudColor);
    menuText_.drawText(hudName, valXText(tr("HUD SIZE: ", "ANZEIGE: "), hudName), -0.39f, 1.0f, hudColor);

    // Key-bindings sub-page entry
    Vec3 kbColor = (menuSelection == OPT_BINDINGS) ? selColor : normColor;
    menuText_.drawText(tr("KEY BINDINGS: ", "TASTEN: "), -0.40f, -0.45f, 1.0f, kbColor);
    menuText_.drawText(">>", valX(tr("KEY BINDINGS: ", "TASTEN: ")), -0.45f, 1.0f, kbColor);

    // Back
    Vec3 backColor = (menuSelection == OPT_BACK) ? selColor : normColor;
    menuText_.drawTextCentered(tr("BACK", "ZURÜCK"), -0.535f, 1.0f, backColor);

    // Controls (short enough to fit the panel)
    menuText_.drawTextCentered(hint("LEFT/RIGHT: CHANGE    ESC: BACK", "LINKS/RECHTS: ÄNDERN  ESC: ZURÜCK",
                                    "LEFT/RIGHT: CHANGE    B: BACK", "LINKS/RECHTS: ÄNDERN  B: ZURÜCK"), -0.58f, 0.5f, Vec3(0.45f, 0.5f, 0.6f));

    present();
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
    renderShockRings(*this);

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
    // Wide enough for the German lines (cause, title, controls).
    quad(-0.615f, -0.635f, 0.615f, 0.635f, Vec3(0.5f, 0.12f, 0.12f));
    quad(-0.60f, -0.62f, 0.60f, 0.62f, Vec3(0.05f, 0.01f, 0.02f));

    menuText_.drawTextCentered(tr("GAME OVER", "SPIEL VORBEI"), 0.47f, 1.5f, Vec3(1.0f, 0.2f, 0.2f));
    auto divider = [&](float y) {
        Vertex line[] = {
            Vertex(Vec3(-0.5f, y, 0), Vec3(0.5f, 0.15f, 0.15f)),
            Vertex(Vec3(0.5f, y, 0), Vec3(0.5f, 0.15f, 0.15f)),
        };
        renderer_->drawLineLoop(line, 2, Vec3(0.5f, 0.15f, 0.15f));
    };
    divider(0.44f);
    const Vec3 dim(0.55f, 0.55f, 0.55f), warm(0.75f, 0.6f, 0.55f);
    // What killed the player, then the health they entered that wave with.
    if (lastHit.valid) {
        std::string cause = tr("KILLED BY ", "GETÖTET VON ");
        cause += DeathCause::causeName(lastHit.cause, german);
        if (lastHit.hasDirection && lastHit.cause != DeathCause::HitCause::Nuke) {
            cause += tr(" FROM ", " VON ");
            cause += DeathCause::directionName(lastHit.screenAngle, german);
        }
        menuText_.drawTextCentered(cause, 0.365f, 0.55f, Vec3(1.0f, 0.5f, 0.4f));
        const int hp = (int)std::lround(std::max(0.0f, waveStartHealth));
        menuText_.drawTextCentered(
            std::string(tr("WAVE ", "WELLE ")) + std::to_string(wave) +
                tr(" ENTERED WITH ", " BEGONNEN MIT ") + std::to_string(hp) + " HP",
            0.31f, 0.55f, warm);
    }
    menuText_.drawTextCentered(tr("SCORE: ", "PUNKTE: ") + std::to_string(score) + (Missions::percent(missions) > 0 ? "   (+" + std::to_string(Missions::percent(missions)) + "%)" : std::string()), 0.215f, 0.95f, Vec3(1.0f, 0.8f, 0.0f));
    menuText_.drawTextCentered((dailyKey ? std::string(dailyNewBest ? tr("BEST TODAY!   ", "TAGESBESTER!   ")
                                                           : tr("TODAY: ", "HEUTE: ")) +
                                                  (dailyNewBest ? std::string() : std::to_string(dailyBest()) + "   ")
                                        : tr("HIGH: ", "REKORD: ") + std::to_string(highScore) + "   ") +
                                   tr("WAVES: ", "WELLEN: ") + std::to_string(wave - 1) + "   KILLS: " +
                                   std::to_string(kills) + tr("   TIME: ", "   ZEIT: ") + RunResults::timeText(runTotals.time),
                               0.15f, 0.55f, dim);
    divider(0.135f);
    // How the run went: hits per weapon, and what cost the most health.
    {
        static const char* const names[RunResults::WEAPONS] = {"RAIL", "LG", "PLASMA", "SNIPER"};
        std::string acc;
        for (int w = 0; w < RunResults::WEAPONS; w++) {
            const int pc = RunResults::accuracy(runTotals, w);
            if (pc >= 0) acc += std::string(acc.empty() ? "" : "   ") + names[w] + " " + std::to_string(pc) + "%";
        }
        menuText_.drawTextCentered(std::string(tr("HITS: ", "TREFFER: ")) + (acc.empty() ? "-" : acc), 0.08f, 0.55f,
                                   Vec3(0.35f, 0.85f, 1.0f));
        int share = 0;
        const int worst = RunResults::worstCause(runTotals, &share);
        if (worst >= 0) {
            menuText_.drawTextCentered(std::string(tr("MOST DAMAGE: ", "AM MEISTEN SCHADEN: ")) +
                                           DeathCause::causeName((DeathCause::HitCause)worst, german) + " " +
                                           std::to_string(share) + "%",
                                       0.028f, 0.55f, warm);
            menuText_.drawTextCentered(tr("DAMAGE BY: ", "SCHADEN DURCH: ") + RunResults::splitText(RunResults::damageSplit(runTotals), german),
                                       -0.022f, 0.5f, warm);
        }
    }
    // The last runs of the same kind as bars, this one bright at the end.
    // A daily run has its own list.
    if (!runTotals.skip) {
        const RunResults::Compare cmp = RunResults::compare(runWavesBefore, runTotals.waves);
        char text[96];
        if (cmp.first)
            snprintf(text, sizeof text, "%s", tr("FIRST RUN OF THIS KIND", "ERSTER RUN DIESER ART"));
        else if (cmp.best)
            snprintf(text, sizeof text, tr("YOUR BEST RUN! BEFORE: %d WAVES", "DEIN BESTER RUN! BISHER: %d WELLEN"), cmp.bestBefore);
        else
            snprintf(text, sizeof text, tr("YOUR AVERAGE: %.1f WAVES   BEST: %d", "DEIN SCHNITT: %.1f WELLEN   BESTER: %d"), cmp.average, cmp.bestBefore);
        menuText_.drawTextCentered(text, -0.075f, 0.55f, cmp.best ? Vec3(0.3f, 1.0f, 0.6f) : dim);
        // Against the pace rival (rival.h).
        const std::string rl = Rival::outcomeText(rivalOutcome, german);
        if (!rl.empty())
            menuText_.drawTextCentered(rl, -0.135f, 0.5f,
                                       rivalOutcome.kind == Rival::Outcome::BEATEN ? Vec3(0.3f, 1.0f, 0.45f)
                                       : rivalOutcome.kind == Rival::Outcome::SHORT ? Vec3(1.0f, 0.4f, 0.35f) : dim);
        std::vector<int> bars(runWavesBefore.end() - std::min<size_t>(runWavesBefore.size(), 9), runWavesBefore.end());
        bars.push_back(runTotals.waves);
        const int top = std::max(1, *std::max_element(bars.begin(), bars.end()));
        const float step = 0.09f, wide = 0.055f, base = -0.36f, high = 0.14f;  // room for the rival line above
        const float left = -0.5f * (step * bars.size() - (step - wide));
        for (size_t i = 0; i < bars.size(); i++) {
            const bool now = i + 1 == bars.size();
            const float x = left + step * i, h = 0.006f + high * bars[i] / top;
            quad(x, base, x + wide, base + h, now ? Vec3(1.0f, 0.8f, 0.0f) : Vec3(0.45f, 0.2f, 0.22f));
            const std::string n = std::to_string(bars[i]);
            menuText_.drawText(n, x + 0.5f * (wide - menuText_.getTextWidth(n, 0.45f)), base + h + 0.004f, 0.45f,
                               now ? Vec3(1.0f, 0.8f, 0.0f) : dim);
        }
        menuText_.drawTextCentered(tr("WAVES CLEARED, LAST RUNS", "GESCHAFFTE WELLEN, LETZTE RUNS"), -0.425f, 0.42f, dim);
    }
    // Overclocks this run unlocked for the shop (unlocks.h).
    {
        const unsigned fresh = Unlocks::unlockedMask(achievementProgress) & ~ocUnlockedAtRunStart;
        std::string names;
        int n = 0;
        for (int i = 0; i < OverclockRules::COUNT && overclock; i++) {
            if (!(fresh & (1u << i))) continue;
            if (n < 2) {
                std::string nm = OverclockRules::nameText(i, overclock->getUpgrades()[i].name, german);
                for (char& c : nm) c = (char)toupper((unsigned char)c);
                names += (n ? ", " : "") + nm;
            }
            n++;
        }
        if (n > 2) names += " +" + std::to_string(n - 2);
        if (n > 0)
{
            const std::string text = std::string(n > 1 ? tr("NEW OVERCLOCKS: ", "NEUE OVERCLOCKS: ")
                                                       : tr("NEW OVERCLOCK: ", "NEUER OVERCLOCK: ")) + names;
            const float wide = menuText_.getTextWidth(text, 0.5f);  // two long names: smaller, inside the frame
            menuText_.drawTextCentered(text, -0.485f, wide > 1.14f ? 0.5f * 1.14f / wide : 0.5f, Vec3(1.0f, 0.35f, 0.9f));
        }
    }
    menuText_.drawTextCentered(hint("SPACE: RETRY   ESC: MENU", "LEERTASTE: NEUSTART  ESC: MENÜ",
                                    PadCombat::leavesWithY(padBinds) ? "START: RETRY   Y: MENU" : "START: RETRY   BACK: MENU",
                                    PadCombat::leavesWithY(padBinds) ? "START: NEUSTART   Y: MENÜ" : "START: NEUSTART   BACK: MENÜ"), -0.57f, 0.6f, Vec3(0.55f, 0.58f, 0.65f));

    present();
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

    menuText_.drawTextCentered(tr("HELP", "HILFE"), 0.33f, 1.35f, Vec3(0.0f, 0.8f, 1.0f));
    Vertex divider[] = {
        Vertex(Vec3(-0.36f, 0.26f, 0), Vec3(0.0f, 0.5f, 0.55f)),
        Vertex(Vec3(0.36f, 0.26f, 0), Vec3(0.0f, 0.5f, 0.55f)),
    };
    renderer_->drawLineLoop(divider, 2, Vec3(0.0f, 0.5f, 0.55f));

    Vec3 headA(0.0f, 0.9f, 1.0f), headG(0.0f, 1.0f, 0.8f), bodyC(0.65f, 0.7f, 0.8f);
    // Rows 0.06 apart (was 0.065) to fit the TAB/F11 row; every body
    // line measures < 0.88 NDC, the panel's inner width (the old German
    // "LEERTASTE SPRUNG/WEITER" row ran past the frame at 0.97).
    // The pad's lines name the buttons as they are bound; long names
    // shrink to the panel.
    const auto pad = [&](int slot) { return std::string(padLabel(slot)); };
    const auto line = [&](const char* en, const char* de, const std::string& padText, float y) {
        const std::string text = padHints ? padText : std::string(tr(en, de));
        menuText_.drawTextCentered(text, y, fminf(0.55f, 0.55f * 0.87f / menuText_.getTextWidth(text, 0.55f)), bodyC);
    };
    using namespace PadCombat;
    menuText_.drawTextCentered("ARENA", 0.18f, 0.7f, headA);
    line("WASD/ARROWS MOVE - SHIFT SPRINT", "WASD/PFEILE LAUFEN - SHIFT SPRINTEN",
         std::string(tr("L-STICK MOVE - ", "L-STICK LAUFEN - ")) + pad(SPRINT) + " SPRINT", 0.12f);
    line("LMB FIRE - 1/2/3/WHEEL WEAPONS", "LMB FEUER - 1/2/3/MAUSRAD WAFFEN",
         pad(FIRE) + "/" + pad(FIRE2) + tr(" FIRE - ", " FEUER - ") + weaponLabel(padBinds, german) + tr(" WEAPONS", " WAFFEN"), 0.06f);
    line("SPACE JUMP - CTRL CROUCH - RMB RAIL ZOOM", "LEERTASTE SPRUNG - STRG DUCKEN - RMT RAIL-ZOOM",
         pad(JUMP) + tr(" JUMP - ", " SPRUNG - ") + pad(CROUCH) + tr(" CROUCH - ", " DUCKEN - ") + pad(ALT) +
             tr(" RAIL ZOOM", " RAIL-ZOOM"), 0.0f);
    line("TAB NEXT WAVE - F11 FULLSCREEN", "TAB NÄCHSTE WELLE - F11 VOLLBILD",
         pad(SPECIAL1) + "/" + pad(SPECIAL2) + "/" + pad(SPECIAL3) + tr(" SPECIALS", " SPEZIAL") + " - START PAUSE", -0.06f);

    menuText_.drawTextCentered("GHOST", -0.14f, 0.7f, headG);
    line("G SCAN - H EMP - N NUKE", "G SCAN - H EMP - N ATOM",
         pad(SPECIAL1) + " SCAN - " + pad(SPECIAL2) + " EMP - " + pad(SPECIAL3) + tr(" NUKE", " ATOM"), -0.20f);
    line("J CLOAK - RMB ADS SCOPE", "J TARNUNG - RMB ZIELFERNROHR",
         pad(SPECIAL4) + tr(" CLOAK - ", " TARNUNG - ") + pad(ALT) + tr(" ADS SCOPE", " ZIELFERNROHR"), -0.26f);

    menuText_.drawTextCentered("NEONARENA - SDL3/GL3", -0.40f, 0.55f, Vec3(0.45f, 0.5f, 0.6f));
    menuText_.drawTextCentered(hint("ESC: BACK", "ESC: ZURÜCK", "B: BACK", "B: ZURÜCK"), -0.465f, 0.6f, Vec3(0.55f, 0.58f, 0.65f));

    present();
}

void Game::renderMapSelect() {
    renderer_->beginFrame();
    renderer_->clear(0.02f, 0.02f, 0.05f, 1.0f);
    float ang = gameTime * 0.12f;
    Vec3 eye(cosf(ang) * 20.0f, 5.0f, sinf(ang) * 20.0f);
    Mat4 view = Mat4::lookAt(eye, Vec3(0, 1.0f, 0), Vec3(0, 1, 0));
    float aspect = (float)renderer_->getWidth() / renderer_->getHeight();
    renderer_->setView(view);
    renderer_->setProjection(Mat4::perspective(1.1f, aspect, 0.1f, 200.0f));
    renderer_->setViewPos(eye);
    renderArena();
    renderer_->endFrame();
    renderer_->beginOverlay();

    auto quad = [&](float x0, float y0, float x1, float y1, Vec3 c) {
        Vertex box[] = {
            Vertex(Vec3(x0, y0, 0), c), Vertex(Vec3(x1, y0, 0), c),
            Vertex(Vec3(x1, y1, 0), c), Vertex(Vec3(x0, y1, 0), c),
        };
        renderer_->drawQuad(box);
    };
    float pulse = 0.5f + 0.5f * sinf(gameTime * 2.2f);
    quad(-0.455f, -0.62f, 0.455f, 0.62f, Vec3(0.0f, 0.45f + 0.17f * pulse, 0.5f + 0.22f * pulse));
    quad(-0.44f, -0.605f, 0.44f, 0.605f, Vec3(0.01f, 0.02f, 0.06f));
    menuText_.drawTextCentered(tr("MAP", "KARTE"), 0.45f - 0.008f, 1.35f, Vec3(0.0f, 0.10f, 0.14f));
    menuText_.drawTextCentered(tr("MAP", "KARTE"), 0.45f, 1.35f, Vec3(0.25f, 0.95f, 1.0f));
    Vertex divider[] = {
        Vertex(Vec3(-0.36f, 0.375f, 0), Vec3(0.0f, 0.5f, 0.55f)),
        Vertex(Vec3(0.36f, 0.375f, 0), Vec3(0.0f, 0.5f, 0.55f)),
    };
    renderer_->drawLineLoop(divider, 2, Vec3(0.0f, 0.5f, 0.55f));

    // Scrolling window of rows around the selection; row 0 is the flat
    // arena, the rest the OA maps found in the pk3s.
    const int rows = (int)mapList.size() + 1, shown = 12;
    int first = std::clamp(mapSelection - shown / 2, 0, std::max(0, rows - shown));
    const int picks = MapPicks::installed(mapList);  // rows 1..picks: the recommended ones
    for (int r = first; r < std::min(rows, first + shown); r++) {
        float y = 0.29f - (r - first) * 0.06f;
        bool sel = r == mapSelection;
        std::string name = r == 0 ? std::string(tr("NEON ARENA (FLAT)", "NEON-ARENA (FLACH)"))
                                  : mapChoiceLabel(mapList[(size_t)r - 1], german);
        bool current = r == 0 ? chosenMap.empty() : mapList[(size_t)r - 1] == chosenMap;
        if (sel) quad(-0.405f, y - 0.010f, 0.405f, y + 0.050f, Vec3(0.0f, 0.20f + 0.06f * pulse, 0.19f + 0.05f * pulse));
        Vec3 c = sel ? Vec3(0.25f, 1.0f, 0.85f) : (current ? Vec3(0.3f, 0.75f, 1.0f) : Vec3(0.55f, 0.58f, 0.62f));
        if (current) menuText_.drawText("*", -0.39f, y, 0.75f, c);
        menuText_.drawText(name, -0.34f, y, 0.75f, c);
        if (const MapPicks::Pick* p = r > 0 ? MapPicks::find(mapList[(size_t)r - 1]) : nullptr) {
            const bool easy = p->level == MapPicks::Level::EASY, hard = p->level == MapPicks::Level::HARD;
            const std::string lv = easy ? tr("EASY", "LEICHT") : hard ? tr("HARD", "SCHWER") : tr("MEDIUM", "MITTEL");
            const Vec3 lc = easy ? Vec3(0.3f, 0.9f, 0.5f) : hard ? Vec3(1.0f, 0.45f, 0.35f) : Vec3(1.0f, 0.8f, 0.3f);
            menuText_.drawText(lv, 0.39f - menuText_.getTextWidth(lv, 0.55f), y + 0.006f, 0.55f, lc * (sel ? 1.0f : 0.75f));
        }
        if (r == picks && picks > 0 && r + 1 < std::min(rows, first + shown)) {
            Vertex line[] = {Vertex(Vec3(-0.39f, y + 0.002f, 0), Vec3(0.0f, 0.4f, 0.45f)),
                             Vertex(Vec3(0.39f, y + 0.002f, 0), Vec3(0.0f, 0.4f, 0.45f))};
            renderer_->drawLineLoop(line, 2, Vec3(0.0f, 0.4f, 0.45f));
        }
    }
    if (mapList.empty())
        menuText_.drawTextCentered(tr("NO OPENARENA MAPS FOUND (NEON_OA_BASE)", "KEINE OPENARENA-KARTEN (NEON_OA_BASE)"),
                                   0.25f, 0.5f, Vec3(1.0f, 0.5f, 0.3f));
    menuText_.drawTextCentered(std::to_string(mapSelection + 1) + " / " + std::to_string(rows) + "    " +
                                   hint("N: NEON LOOK ", "N: NEON-LOOK ", "X: NEON LOOK ", "X: NEON-LOOK ") + (mapNeon ? "ON" : tr("OFF", "AUS")),
                               -0.46f, 0.5f, Vec3(0.45f, 0.5f, 0.6f));
    menuText_.drawTextCentered(hint("UP/DOWN  PGUP/PGDN", "HOCH/RUNTER  BILD AUF/AB", "UP/DOWN   LB/RB: PAGE", "HOCH/RUNTER   LB/RB: SEITE"), -0.51f, 0.5f,
                               Vec3(0.45f, 0.5f, 0.6f));
    menuText_.drawTextCentered(hint("ENTER: SELECT  ESC: BACK", "ENTER: WÄHLEN  ESC: ZURÜCK", "A: SELECT  B: BACK", "A: WÄHLEN  B: ZURÜCK"), -0.56f, 0.5f,
                               Vec3(0.45f, 0.5f, 0.6f));
    present();
}

void Game::renderLoading(const std::string& what) {
    renderer_->beginFrame();
    renderer_->clear(0.02f, 0.02f, 0.05f, 1.0f);
    renderer_->endFrame();
    renderer_->beginOverlay();
    Vertex box[] = {
        Vertex(Vec3(-0.40f, -0.10f, 0), Vec3(0.0f, 0.45f, 0.5f)), Vertex(Vec3(0.40f, -0.10f, 0), Vec3(0.0f, 0.45f, 0.5f)),
        Vertex(Vec3(0.40f, 0.12f, 0), Vec3(0.0f, 0.45f, 0.5f)), Vertex(Vec3(-0.40f, 0.12f, 0), Vec3(0.0f, 0.45f, 0.5f)),
    };
    renderer_->drawQuad(box);
    Vertex inner[] = {
        Vertex(Vec3(-0.39f, -0.09f, 0), Vec3(0.01f, 0.02f, 0.06f)), Vertex(Vec3(0.39f, -0.09f, 0), Vec3(0.01f, 0.02f, 0.06f)),
        Vertex(Vec3(0.39f, 0.11f, 0), Vec3(0.01f, 0.02f, 0.06f)), Vertex(Vec3(-0.39f, 0.11f, 0), Vec3(0.01f, 0.02f, 0.06f)),
    };
    renderer_->drawQuad(inner);
    menuText_.drawTextCentered(tr("LOADING", "LADE"), 0.03f, 0.9f, Vec3(0.25f, 0.95f, 1.0f));
    menuText_.drawTextCentered(mapChoiceLabel(what, german), -0.05f, 0.6f, Vec3(0.55f, 0.6f, 0.72f));
    renderer_->applyColorAid(colorAid);
    SDL_GL_SwapWindow(window_);  // not present(): a load frame is no screenshot frame
}

void Game::renderDaily() {
    renderer_->beginFrame();
    renderer_->clear(0.02f, 0.02f, 0.05f, 1.0f);
    const float ang = gameTime * 0.12f;
    const Vec3 eye(cosf(ang) * 20.0f, 5.0f, sinf(ang) * 20.0f);
    renderer_->setView(Mat4::lookAt(eye, Vec3(0, 1.0f, 0), Vec3(0, 1, 0)));
    renderer_->setProjection(Mat4::perspective(1.1f, (float)renderer_->getWidth() / renderer_->getHeight(), 0.1f, 200.0f));
    renderer_->setViewPos(eye);
    renderArena();
    renderer_->endFrame();
    renderer_->beginOverlay();

    auto quad = [&](float x0, float y0, float x1, float y1, Vec3 c) {
        Vertex box[] = {
            Vertex(Vec3(x0, y0, 0), c), Vertex(Vec3(x1, y0, 0), c),
            Vertex(Vec3(x1, y1, 0), c), Vertex(Vec3(x0, y1, 0), c),
        };
        renderer_->drawQuad(box);
    };
    const float pulse = 0.5f + 0.5f * sinf(gameTime * 2.2f);
    quad(-0.635f, -0.66f, 0.635f, 0.62f, Vec3(0.0f, 0.45f + 0.17f * pulse, 0.5f + 0.22f * pulse));
    quad(-0.62f, -0.645f, 0.62f, 0.605f, Vec3(0.01f, 0.02f, 0.06f));
    const char* title = tr("DAILY CHALLENGE", "TAGES-CHALLENGE");
    menuText_.drawTextCentered(title, 0.45f - 0.008f, 1.35f, Vec3(0.0f, 0.10f, 0.14f));
    menuText_.drawTextCentered(title, 0.45f, 1.35f, Vec3(0.25f, 0.95f, 1.0f));

    // Today: date, rule, best try.
    const Daily::Rule& r = Daily::ruleOf(dailyPageKey);
    const Vec3 grey(0.5f, 0.55f, 0.6f);
    menuText_.drawTextCentered(Daily::dateText(dailyPageKey, german), 0.375f, 0.6f, grey);
    menuText_.drawTextCentered(tr(r.name, r.nameDe), 0.26f, 1.2f, Vec3(1.0f, 0.8f, 0.2f));
    menuText_.drawTextCentered(dailyText(dailyPageKey), 0.19f, 0.6f, Vec3(0.8f, 0.75f, 0.6f));
    auto result = [&](const Daily::Result& d) {
        return std::to_string(d.score) + tr("   WAVES ", "   WELLEN ") + std::to_string(d.waves) +
               tr("   TRIES ", "   VERSUCHE ") + std::to_string(d.tries);
    };
    const Daily::Result* now = Daily::find(dailyResults, dailyPageKey);
    menuText_.drawTextCentered(now ? tr("BEST ", "BESTER ") + result(*now) : std::string(tr("NOT PLAYED YET", "NOCH NICHT GESPIELT")),
                               0.10f, 0.65f, now ? Vec3(0.3f, 1.0f, 0.6f) : Vec3(0.75f, 0.8f, 0.85f));

    // The six days before, played or not.
    Vertex divider[] = {
        Vertex(Vec3(-0.54f, 0.06f, 0), Vec3(0.0f, 0.5f, 0.55f)),
        Vertex(Vec3(0.54f, 0.06f, 0), Vec3(0.0f, 0.5f, 0.55f)),
    };
    renderer_->drawLineLoop(divider, 2, Vec3(0.0f, 0.5f, 0.55f));
    for (int i = 1; i <= 6; i++) {
        const int key = Daily::keyOfDay(Daily::dayNumber(dailyPageKey) - i);
        const Daily::Rule& old = Daily::ruleOf(key);
        const Daily::Result* d = Daily::find(dailyResults, key);
        const float y = -0.02f - (i - 1) * 0.08f;
        const Vec3 c = d ? Vec3(0.75f, 0.8f, 0.85f) : Vec3(0.35f, 0.38f, 0.42f);
        menuText_.drawText(Daily::dateText(key, german).substr(german ? 0 : 5, german ? 6 : 5), -0.57f, y, 0.55f, c);
        menuText_.drawText(tr(old.name, old.nameDe), -0.40f, y, 0.55f, c);
        const std::string s = d ? std::to_string(d->score) + tr("  WAVES ", "  WELLEN ") + std::to_string(d->waves) : std::string("-");
        menuText_.drawText(s, 0.57f - menuText_.getTextWidth(s, 0.55f), y, 0.55f, c);
    }
    menuText_.drawTextCentered(hint("ENTER: START   ESC: BACK", "ENTER: STARTEN   ESC: ZURÜCK", "A: START   B: BACK", "A: STARTEN   B: ZURÜCK"), -0.59f, 0.65f,
                               Vec3(0.25f, 1.0f, 0.85f));
    present();
}

void Game::renderAchievements() {
    renderer_->beginFrame();
    renderer_->clear(0.02f, 0.02f, 0.05f, 1.0f);
    float ang = gameTime * 0.12f;
    Vec3 eye(cosf(ang) * 20.0f, 5.0f, sinf(ang) * 20.0f);
    Mat4 view = Mat4::lookAt(eye, Vec3(0, 1.0f, 0), Vec3(0, 1, 0));
    float aspect = (float)renderer_->getWidth() / renderer_->getHeight();
    renderer_->setView(view);
    renderer_->setProjection(Mat4::perspective(1.1f, aspect, 0.1f, 200.0f));
    renderer_->setViewPos(eye);
    renderArena();
    renderer_->endFrame();
    renderer_->beginOverlay();

    auto quad = [&](float x0, float y0, float x1, float y1, Vec3 c) {
        Vertex box[] = {
            Vertex(Vec3(x0, y0, 0), c), Vertex(Vec3(x1, y0, 0), c),
            Vertex(Vec3(x1, y1, 0), c), Vertex(Vec3(x0, y1, 0), c),
        };
        renderer_->drawQuad(box);
    };
    auto upper = [](std::string t) {
        for (char& c : t) c = (char)toupper((unsigned char)c);
        return t;
    };
    const float pulse = 0.5f + 0.5f * sinf(gameTime * 2.2f);
    quad(-0.635f, -0.66f, 0.635f, 0.62f, Vec3(0.0f, 0.45f + 0.17f * pulse, 0.5f + 0.22f * pulse));
    quad(-0.62f, -0.645f, 0.62f, 0.605f, Vec3(0.01f, 0.02f, 0.06f));
    const char* title = tr("ACHIEVEMENTS", "ERFOLGE");
    menuText_.drawTextCentered(title, 0.45f - 0.008f, 1.35f, Vec3(0.0f, 0.10f, 0.14f));
    menuText_.drawTextCentered(title, 0.45f, 1.35f, Vec3(0.25f, 0.95f, 1.0f));

    // Summary: achievements done, overclocks open (unlocks.h).
    const auto& p = achievementProgress;
    int open = 0;
    for (int i = 0; i < OverclockRules::COUNT; i++) open += Unlocks::isUnlocked(i, p) ? 1 : 0;
    const int total = (int)AchievementSystem::ID::COUNT;
    menuText_.drawTextCentered(std::to_string(p.totalAchievements) + "/" + std::to_string(total) +
                                   tr(" DONE     OVERCLOCKS ", " GESCHAFFT     OVERCLOCKS ") +
                                   std::to_string(open) + "/" + std::to_string((int)OverclockRules::COUNT),
                               0.385f, 0.55f, Vec3(0.55f, 0.75f, 0.8f));

    // Scrolling window: name and status on one line, the description and
    // the overclock it opens below. Locked secret ones stay hidden.
    const int shown = 6;
    const int first = std::clamp(achSelection - shown / 2, 0, std::max(0, total - shown));
    for (int r = first; r < std::min(total, first + shown); r++) {
        const auto id = (AchievementSystem::ID)r;
        const auto& a = AchievementSystem::getAchievement(id);
        const bool done = p.isUnlocked(id);
        const bool hidden = a.secret && !done;
        const bool sel = r == achSelection;
        const float y = 0.26f - (r - first) * 0.135f;
        if (sel) quad(-0.595f, y - 0.075f, 0.595f, y + 0.068f, Vec3(0.0f, 0.16f + 0.05f * pulse, 0.16f + 0.04f * pulse));
        const Vec3 nameCol = done ? Vec3(0.3f, 1.0f, 0.6f) : (sel ? Vec3(0.85f, 0.9f, 0.95f) : Vec3(0.55f, 0.58f, 0.62f));
        menuText_.drawText(hidden ? tr("SECRET", "GEHEIM") : upper(AchievementSystem::nameOf(id, german)), -0.57f, y, 0.7f, nameCol);
        std::string status;
        int cur = 0, goal = 0;
        if (done) status = tr("DONE", "GESCHAFFT");
        else if (!hidden && AchievementSystem::progressOf(p, id, cur, goal))
            status = std::to_string(cur) + "/" + std::to_string(goal);
        if (!status.empty())
            menuText_.drawText(status, 0.57f - menuText_.getTextWidth(status, 0.6f), y, 0.6f,
                               done ? Vec3(0.3f, 1.0f, 0.6f) : Vec3(0.9f, 0.75f, 0.3f));
        const Vec3 descCol = Vec3(0.5f, 0.55f, 0.6f) * (sel ? 1.3f : 1.0f);
        menuText_.drawText(hidden ? "???" : upper(AchievementSystem::descriptionOf(id, german)), -0.57f, y - 0.055f, 0.45f, descCol);
        const int oc = Unlocks::overclockFor(id);
        if (oc >= 0 && overclock) {
            const std::string tag = "> " + upper(OverclockRules::nameText(oc, overclock->getUpgrades()[oc].name, german));
            menuText_.drawText(tag, 0.57f - menuText_.getTextWidth(tag, 0.45f), y - 0.055f, 0.45f,
                               Vec3(1.0f, 0.35f, 0.9f) * (done ? 1.0f : 0.6f));
        }
    }
    menuText_.drawTextCentered(std::to_string(achSelection + 1) + " / " + std::to_string(total), -0.55f, 0.5f,
                               Vec3(0.45f, 0.5f, 0.6f));
    menuText_.drawTextCentered(hint("UP/DOWN  PGUP/PGDN   ESC: BACK", "HOCH/RUNTER  BILD AUF/AB   ESC: ZURÜCK",
                                    "UP/DOWN   LB/RB: PAGE   B: BACK", "HOCH/RUNTER   LB/RB: SEITE   B: ZURÜCK"),
                               -0.61f, 0.5f, Vec3(0.45f, 0.5f, 0.6f));
    present();
}
