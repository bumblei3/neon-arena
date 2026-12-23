// hud.cpp - HUD rendering functions implementation
#include <cctype>
#include "ui/hud.h"
#include "core/perf_profiler.h"
#include <cmath>
#include <cstdio>
#include <algorithm>
#include "ai/last_bots.h"

void renderMinimap(Game& game) {
    // Square minimap, top-right. NDC x and y map to different pixel
    // counts, so width/height are derived separately from a pixel size
    // (a single NDC size stretched the map 16:9 and smeared the icons).
    float sizePx = 160.0f;
    float mapW = sizePx / (float)game.renderer_->getWidth() * 2.0f;
    float mapH = sizePx / (float)game.renderer_->getHeight() * 2.0f;
    float mapX = 0.97f - mapW;
    float mapY = 0.97f - mapH;
    float scaleX = mapW / (game.arenaSize * 2.0f);
    float scaleY = mapH / (game.arenaSize * 2.0f);
    float W = (float)game.renderer_->getWidth();
    float H = (float)game.renderer_->getHeight();

    // Border
    Vertex border[] = {
        Vertex(Vec3(mapX - 0.008f, mapY - 0.012f, -0.11f), Vec3(0.15f, 0.45f, 0.5f)),
        Vertex(Vec3(mapX + mapW + 0.008f, mapY - 0.012f, -0.11f), Vec3(0.15f, 0.45f, 0.5f)),
        Vertex(Vec3(mapX + mapW + 0.008f, mapY + mapH + 0.012f, -0.11f), Vec3(0.15f, 0.45f, 0.5f)),
        Vertex(Vec3(mapX - 0.008f, mapY + mapH + 0.012f, -0.11f), Vec3(0.15f, 0.45f, 0.5f)),
    };
    game.renderer_->drawQuad(border);

    // Hintergrund
    Vertex bg[] = {
        Vertex(Vec3(mapX, mapY, -0.1f), Vec3(0.06f, 0.08f, 0.16f)),
        Vertex(Vec3(mapX + mapW, mapY, -0.1f), Vec3(0.06f, 0.08f, 0.16f)),
        Vertex(Vec3(mapX + mapW, mapY + mapH, -0.1f), Vec3(0.06f, 0.08f, 0.16f)),
        Vertex(Vec3(mapX, mapY + mapH, -0.1f), Vec3(0.06f, 0.08f, 0.16f)),
    };
    game.renderer_->drawQuad(bg);

    // Spieler (weiß)
    float px = mapX + (game.player.pos.x + game.arenaSize) * scaleX;
    float py = mapY + (game.player.pos.z + game.arenaSize) * scaleY;
    float psx = 20.0f / W, psy = 20.0f / H;
    Vertex playerIcon[] = {
        Vertex(Vec3(px - psx, py - psy, -0.05f), Vec3(1.0f, 1.0f, 1.0f)),
        Vertex(Vec3(px + psx, py - psy, -0.05f), Vec3(1.0f, 1.0f, 1.0f)),
        Vertex(Vec3(px + psx, py + psy, -0.05f), Vec3(1.0f, 1.0f, 1.0f)),
        Vertex(Vec3(px - psx, py + psy, -0.05f), Vec3(1.0f, 1.0f, 1.0f)),
    };
    game.renderer_->drawQuad(playerIcon);

    // Gegner (rot/orange)
    for (auto& bot : game.bots) {
        if (!bot.alive) continue;
        float bx = mapX + (bot.pos.x + game.arenaSize) * scaleX;
        float by = mapY + (bot.pos.z + game.arenaSize) * scaleY;
        float bsx = 12.0f / W, bsy = 12.0f / H;
        if (GhostRules::stealthHidden(game.loadout == Loadout::GHOST, bot.botType, bot.ghostMarked != 0)) continue;
        Vec3 botColor = (bot.botType == 4) ? Vec3(1.0f, 0.8f, 0.0f)
            : (bot.botType == 6) ? Vec3(1.0f, 0.15f, 0.1f)
            : (bot.ghostMarked ? Vec3(1.0f, 0.3f, 0.8f) : Vec3(1.0f, 0.3f, 0.0f));
        Vertex botIcon[] = {
            Vertex(Vec3(bx - bsx, by - bsy, -0.05f), botColor),
            Vertex(Vec3(bx + bsx, by - bsy, -0.05f), botColor),
            Vertex(Vec3(bx + bsx, by + bsy, -0.05f), botColor),
            Vertex(Vec3(bx - bsx, by + bsy, -0.05f), botColor),
        };
        game.renderer_->drawQuad(botIcon);
    }

    if (game.loadout == Loadout::GHOST &&
        (game.nukePaintTimer > 0.0f || game.nukeInboundTimer > 0.0f)) {
        float nx = mapX + (game.nukeX + game.arenaSize) * scaleX;
        float ny = mapY + (game.nukeZ + game.arenaSize) * scaleY;
        float nsx = 14.0f / W, nsy = 14.0f / H;
        Vec3 nukeCol(1.0f, 0.15f, 0.05f);
        Vertex nukeIcon[] = {
            Vertex(Vec3(nx - nsx, ny - nsy, -0.04f), nukeCol),
            Vertex(Vec3(nx + nsx, ny - nsy, -0.04f), nukeCol),
            Vertex(Vec3(nx + nsx, ny + nsy, -0.04f), nukeCol),
            Vertex(Vec3(nx - nsx, ny + nsy, -0.04f), nukeCol),
        };
        game.renderer_->drawQuad(nukeIcon);
    }

    // Power-Ups (grün/gelb)
    for (auto& pu : game.powerUps) {
        float pux = mapX + (pu.pos.x + game.arenaSize) * scaleX;
        float puy = mapY + (pu.pos.z + game.arenaSize) * scaleY;
        float pusx = 10.0f / W, pusy = 10.0f / H;
        Vec3 puColor;
        switch (pu.type) {
            case 0: puColor = Vec3(0.0f, 1.0f, 0.3f); break;
            case 1: puColor = Vec3(1.0f, 0.8f, 0.0f); break;
            case 2: puColor = Vec3(1.0f, 0.3f, 0.0f); break;
            default: puColor = Vec3(1.0f, 1.0f, 1.0f); break;
        }
        Vertex puIcon[] = {
            Vertex(Vec3(pux - pusx, puy - pusy, -0.05f), puColor),
            Vertex(Vec3(pux + pusx, puy - pusy, -0.05f), puColor),
            Vertex(Vec3(pux + pusx, puy + pusy, -0.05f), puColor),
            Vertex(Vec3(pux - pusx, puy + pusy, -0.05f), puColor),
        };
        game.renderer_->drawQuad(puIcon);
    }
}

void renderHUD(Game& game) {
    // Simple HUD using OpenGL lines
    // Dynamic crosshair - pulses on hit
    float cx = 0.0f, cy = 0.0f;
    float chSize = game.zoomed() ? 0.015f : 0.03f;
    float chPulse = (game.hitFeedbackTimer > 0.0f) ? 1.5f + sinf(game.hitFeedbackTimer * 20.0f) * 0.3f : 1.0f;
    chSize *= chPulse;
    Vec3 chColor(0.0f, 1.0f, 0.8f);
    if (game.loadout == Loadout::GHOST) {
        chColor = Vec3(0.3f, 0.75f, 1.0f);
    }
    // Lightning held on a bot out of its reach: the crosshair goes grey
    // before the first beam (a real run fired 24-48 beams a wave at bots
    // out of reach in waves 2-4; the hint came only while firing).
    const bool lgOutOfReach = game.currentWeapon == WeaponType::LIGHTNING_GUN && !game.tutorialActive &&
                              ArenaWeapons::lightningTooFar(game.aimedBotDistance(ArenaWeapons::LIGHTNING_AIM_COS),
                                                            game.lightningReach());
    if (lgOutOfReach) chColor = Vec3(0.55f, 0.55f, 0.6f);
    // A bot the beam would hit now, wherever it is aimed: a ring round the
    // crosshair. The grey alone left 82 % of a real run's beams on
    // hydronex without a target.
    if (game.currentWeapon == WeaponType::LIGHTNING_GUN && game.state == GameState::PLAYING) {
        std::vector<Entity*> inReach;
        findLightningTargets(game.player.pos, game, inReach);
        if (!inReach.empty()) {
            chColor = Vec3(0.8f, 0.92f, 1.0f);
            constexpr int kSegs = 24;
            for (const float r : {0.060f, 0.064f}) {
                Vertex ring[kSegs];
                for (int i = 0; i < kSegs; i++) {
                    const float a = 6.2831853f * (float)i / kSegs;
                    ring[i] = Vertex(Vec3(cx + cosf(a) * r * 9.0f / 16.0f, cy + sinf(a) * r, 0), chColor);
                }
                game.renderer_->drawLineLoop(ring, kSegs, chColor);
            }
        }
    }
    if (game.hitFeedbackTimer > 0.0f) {
        chColor = Vec3(1.0f, 0.3f, 0.0f);  // Flash red on hit
    }

    // Horizontal line
    Vertex chH[] = {
        Vertex(Vec3(cx - chSize, cy, 0), chColor),
        Vertex(Vec3(cx + chSize, cy, 0), chColor),
    };
    game.renderer_->drawLineLoop(chH, 2, chColor);

    // Vertical line
    Vertex chV[] = {
        Vertex(Vec3(cx, cy - chSize, 0), chColor),
        Vertex(Vec3(cx, cy + chSize, 0), chColor),
    };
    game.renderer_->drawLineLoop(chV, 2, chColor);

    // The lightning fired at a bot out of its reach (fireLightning).
    if (game.lgTooFarT > 0.0f && game.currentWeapon == WeaponType::LIGHTNING_GUN)
        game.menuText_.drawTextCentered(game.tr("TOO FAR FOR THE LIGHTNING - 1: RAILGUN", "ZU WEIT FÜR DEN BLITZ - 1: RAILGUN"),
                                        -0.17f, 0.45f, Vec3(1.0f, 0.65f, 0.2f));

    // Hitmarker: brief diagonal ticks at the crosshair on a damaging hit
    // (red and wider for a kill)
    const bool killMark = game.killmarkerTimer > 0.0f;
    if (killMark || game.hitmarkerTimer > 0.0f) {
        float hmSize = killMark ? 0.06f : 0.045f;
        float hmGap = killMark ? 0.018f + 0.02f * (1.0f - game.killmarkerTimer / 0.35f) : 0.018f;
        Vec3 hmColor = (killMark ? Vec3(1.0f, 0.2f, 0.12f) : Vec3(1.0f, 0.85f, 0.3f)) *
                       fminf(1.0f, (killMark ? game.killmarkerTimer : game.hitmarkerTimer) / 0.15f);
        Vertex diag[4][2] = {
            { Vertex(Vec3(cx - hmGap - hmSize, cy + hmGap + hmSize, 0), hmColor),
              Vertex(Vec3(cx - hmGap, cy + hmGap, 0), hmColor) },
            { Vertex(Vec3(cx + hmGap, cy + hmGap, 0), hmColor),
              Vertex(Vec3(cx + hmGap + hmSize, cy + hmGap + hmSize, 0), hmColor) },
            { Vertex(Vec3(cx - hmGap - hmSize, cy - hmGap - hmSize, 0), hmColor),
              Vertex(Vec3(cx - hmGap, cy - hmGap, 0), hmColor) },
            { Vertex(Vec3(cx + hmGap, cy - hmGap, 0), hmColor),
              Vertex(Vec3(cx + hmGap + hmSize, cy - hmGap - hmSize, 0), hmColor) },
        };
        for (auto& d : diag) game.renderer_->drawLineLoop(d, 2, hmColor);
    }

    // Hit direction: a red arc on a ring round the crosshair, pointing at
    // where the damage came from (top = ahead, bottom = behind). It tracks
    // the source's world position, so it swings round as the player turns.
    {
        const float ringY = 0.30f, thickY = 0.05f;   // HUD box is 16:9 over -1..1,
        const float xScale = 9.0f / 16.0f;           // so circles squeeze x by 9/16
        const float halfArc = 0.30f;                 // rad either side of the source
        const int segs = 8;
        for (const auto& ind : game.hitDirs.items) {
            if (!ind.active()) continue;
            const float a = HitDirection::screenAngle(game.player.pos.x, game.player.pos.z,
                                                      game.player.yaw, ind.srcX, ind.srcZ);
            // Stays near full brightness for most of its life, then fades.
            const float f = ind.fade();
            const float bright = fminf(1.0f, f * 2.0f) * (0.5f + 0.5f * ind.strength);
            for (int s = 0; s < segs; s++) {
                const float t0 = (float)s / segs, t1 = (float)(s + 1) / segs;
                const float a0 = a - halfArc + 2.0f * halfArc * t0;
                const float a1 = a - halfArc + 2.0f * halfArc * t1;
                // Brightest in the middle, tapering to the arc's ends.
                const float mid = 1.0f - fabsf((t0 + t1) - 1.0f);
                const Vec3 col = Vec3(1.0f, 0.22f, 0.15f) * (bright * (0.55f + 0.45f * mid));
                const float r0 = ringY, r1 = ringY + thickY;
                Vertex seg[] = {
                    Vertex(Vec3(sinf(a0) * r0 * xScale, cosf(a0) * r0, -0.02f), col),
                    Vertex(Vec3(sinf(a0) * r1 * xScale, cosf(a0) * r1, -0.02f), col),
                    Vertex(Vec3(sinf(a1) * r1 * xScale, cosf(a1) * r1, -0.02f), col),
                    Vertex(Vec3(sinf(a1) * r0 * xScale, cosf(a1) * r0, -0.02f), col),
                };
                game.renderer_->drawQuad(seg);
            }
        }
    }

    // Last bots of a wave (last_bots.h): a pulsing cyan arrowhead on a
    // ring outside the hit arcs points at each one left, turning with
    // the player like the hit arcs.
    if (LastBots::showArrows(game.lastBotsT)) {
        const float xScale = 9.0f / 16.0f, ring = 0.40f, len = 0.06f, half = 0.18f;
        const float pulse = 0.65f + 0.35f * sinf(game.gameTime * 6.0f);
        const Vec3 col = Vec3(0.2f, 0.95f, 1.0f) * pulse;
        for (const auto& bot : game.bots) {
            if (!bot.alive) continue;
            const float a = HitDirection::screenAngle(game.player.pos.x, game.player.pos.z,
                                                      game.player.yaw, bot.pos.x, bot.pos.z);
            auto at = [&](float ang, float r) { return Vec3(sinf(ang) * r * xScale, cosf(ang) * r, -0.02f); };
            const float rb = ring / cosf(half) * 0.98f;
            Vertex tip[] = {Vertex(at(a, ring + len), col), Vertex(at(a - half * 0.5f, rb), col),
                            Vertex(at(a, ring + len * 0.35f), col), Vertex(at(a + half * 0.5f, rb), col)};
            game.renderer_->drawQuad(tip);
        }
    }

    // Tutorial panel (top center): step, task, hint, progress.
    if (game.tutorialActive) {
        const Tutorial::State& t = game.tutorial;
        const Tutorial::Keys keys = game.tutorialKeys();
        auto box = [&](float x0, float y0, float x1, float y1, Vec3 c) {
            Vertex v[] = {Vertex(Vec3(x0, y0, -0.03f), c), Vertex(Vec3(x1, y0, -0.03f), c),
                          Vertex(Vec3(x1, y1, -0.03f), c), Vertex(Vec3(x0, y1, -0.03f), c)};
            game.renderer_->drawQuad(v);
        };
        const float pw = 0.56f, top = 0.93f, bottom = 0.62f;
        box(-pw - 0.008f, bottom - 0.012f, pw + 0.008f, top + 0.012f, Vec3(0.0f, 0.45f, 0.5f));
        box(-pw, bottom, pw, top, Vec3(0.02f, 0.04f, 0.08f));
        const bool ok = t.cleared > 0.0f;
        std::string head = t.done() ? std::string("TUTORIAL")
                                    : "TUTORIAL " + std::to_string(t.number()) + "/" +
                                          std::to_string(Tutorial::STEP_COUNT);
        game.menuText_.drawTextCentered(head, 0.865f, 0.5f, Vec3(0.0f, 0.9f, 1.0f));
        const Vec3 taskColor = ok ? Vec3(0.3f, 1.0f, 0.4f) : Vec3(1.0f, 1.0f, 1.0f);
        std::string task = Tutorial::text(t, 0, game.german, keys);
        if (ok) task = "OK!  " + task;
        // Long lines (German, rebound key names) shrink to fit the panel.
        const float maxW = 2.0f * pw - 0.06f;
        auto fit = [&](const std::string& str, float scale) {
            const float w = game.menuText_.getTextWidth(str, scale);
            return w > maxW ? scale * maxW / w : scale;
        };
        game.menuText_.drawTextCentered(task, 0.78f, fit(task, 0.62f), taskColor);
        const std::string hint = Tutorial::text(t, 1, game.german, keys);
        game.menuText_.drawTextCentered(hint, 0.705f, fit(hint, 0.45f), Vec3(0.6f, 0.65f, 0.75f));
        const float frac = ok ? 1.0f : t.fraction();
        if (t.step == Tutorial::Step::Look || t.step == Tutorial::Step::Move) {
            const float bx0 = -0.3f, bx1 = 0.3f, by0 = 0.645f, by1 = 0.66f;
            box(bx0, by0, bx1, by1, Vec3(0.1f, 0.15f, 0.2f));
            box(bx0, by0, bx0 + (bx1 - bx0) * frac, by1, Vec3(0.0f, 0.85f, 0.9f));
        }
    }

    // Health, armor, air (bottom left)
    game.hudGroup(-0.97f, -0.97f);
    float hbWidth = 0.4f;
    float hbHeight = 0.03f;
    float hbX = -0.8f;
    float hbY = -0.85f;
    float healthPct = fmaxf(0.0f, fminf(1.0f, game.player.health / game.maxHealth));
    Vec3 hpColor(1.0f - healthPct, healthPct, 0.0f);

    // Background (filled dark track + outline). drawQuad: the HUD's flat
    // colors (drawTriangles is the lit 3D shader, whose cyan rim glow
    // turned the bar teal whatever the health).
    const Vec3 trackColor(0.2f, 0.2f, 0.2f);
    Vertex bgFill[] = {Vertex(Vec3(hbX, hbY, -0.03f), trackColor),
                       Vertex(Vec3(hbX + hbWidth, hbY, -0.03f), trackColor),
                       Vertex(Vec3(hbX + hbWidth, hbY + hbHeight, -0.03f), trackColor),
                       Vertex(Vec3(hbX, hbY + hbHeight, -0.03f), trackColor)};
    game.renderer_->drawQuad(bgFill);

    // Health fill (width = health fraction; green -> red)
    if (healthPct > 0.0f) {
        Vertex fill[] = {Vertex(Vec3(hbX, hbY, -0.03f), hpColor),
                         Vertex(Vec3(hbX + hbWidth * healthPct, hbY, -0.03f), hpColor),
                         Vertex(Vec3(hbX + hbWidth * healthPct, hbY + hbHeight, -0.03f), hpColor),
                         Vertex(Vec3(hbX, hbY + hbHeight, -0.03f), hpColor)};
        game.renderer_->drawQuad(fill);
    }

    Vertex bg[] = {
        Vertex(Vec3(hbX, hbY, 0), Vec3(0.2f, 0.2f, 0.2f)),
        Vertex(Vec3(hbX + hbWidth, hbY, 0), Vec3(0.2f, 0.2f, 0.2f)),
        Vertex(Vec3(hbX + hbWidth, hbY + hbHeight, 0), Vec3(0.2f, 0.2f, 0.2f)),
        Vertex(Vec3(hbX, hbY + hbHeight, 0), Vec3(0.2f, 0.2f, 0.2f)),
    };
    game.renderer_->drawLineLoop(bg, 4, Vec3(0.2f, 0.2f, 0.2f));

    // Armor (map pickups): a thin yellow bar above the health bar.
    if (game.armor > 0.0f) {
        const float ap = fminf(1.0f, game.armor / MapItems::ARMOR_MAX);
        const float ay = hbY + hbHeight + 0.012f, ah = 0.014f;
        const Vec3 ac(1.0f, 0.85f, 0.1f);
        Vertex af[] = {Vertex(Vec3(hbX, ay, -0.03f), ac), Vertex(Vec3(hbX + hbWidth * ap, ay, -0.03f), ac),
                       Vertex(Vec3(hbX + hbWidth * ap, ay + ah, -0.03f), ac), Vertex(Vec3(hbX, ay + ah, -0.03f), ac)};
        game.renderer_->drawQuad(af);
        game.menuText_.drawText(std::to_string((int)ceilf(game.armor)), hbX + hbWidth + 0.02f, ay - 0.005f, 0.6f, ac);
    }
    // Air (head under a liquid, underwater.h): a cyan bar above the
    // health and armor bars, red and blinking once drowning.
    if (game.mapArena && game.underwater.lastLevel == 3) {
        const float af = Underwater::airFraction(game.underwater);
        const float ay = hbY + hbHeight + 0.04f, ah = 0.014f;
        const bool out = af <= 0.0f;
        const float blink = out ? (0.55f + 0.45f * sinf(game.gameTime * 10.0f)) : 1.0f;
        const Vec3 c = (out ? Vec3(1.0f, 0.2f, 0.15f) : Vec3(0.3f, 0.85f, 1.0f)) * blink;
        const float w = hbWidth * (out ? 1.0f : af);
        Vertex q[] = {Vertex(Vec3(hbX, ay, -0.03f), c), Vertex(Vec3(hbX + w, ay, -0.03f), c),
                      Vertex(Vec3(hbX + w, ay + ah, -0.03f), c), Vertex(Vec3(hbX, ay + ah, -0.03f), c)};
        game.renderer_->drawQuad(q);
        game.menuText_.drawText(game.german ? "LUFT" : "AIR", hbX + hbWidth + 0.02f, ay - 0.005f, 0.6f, c);
    }
    game.hudGroupEnd();
    // Pickup line (map items), fading out above the crosshair area.
    if (game.pickupMsgTimer > 0.0f && !game.pickupMsg.empty()) {
        const float f = fminf(1.0f, game.pickupMsgTimer / 0.5f);
        game.menuText_.drawTextCentered(game.pickupMsg, -0.45f, 0.75f, Vec3(0.4f, 1.0f, 0.6f) * f);
    }

    // Score, Wave, Kills (using text). Not grown in the tutorial, whose
    // panel sits next to them.
    if (!game.tutorialActive) game.hudGroup(-0.97f, 0.97f);
    game.menuText_.drawText(game.tr("SCORE: ", "PUNKTE: ") + std::to_string(game.score) +
                                (Missions::percent(game.missions) > 0 ? "  +" + std::to_string(Missions::percent(game.missions)) + "%" : std::string()), -0.95f, 0.9f, 1.0f, Vec3(1.0f, 0.8f, 0.0f));
    if (!game.tutorialActive)  // no waves in the tutorial
        game.menuText_.drawText(game.tr("WAVE: ", "WELLE: ") + std::to_string(game.wave) +
                                    (game.stakesWave > 0 ? game.tr("  STAKES ", "  EINSATZ ") + std::to_string(game.stakesWave) : std::string()), -0.95f, 0.83f, 1.0f, Vec3(0.0f, 0.8f, 1.0f));
    game.menuText_.drawText("KILLS: " + std::to_string(game.kills), -0.95f, 0.76f, 1.0f, Vec3(0.8f, 0.3f, 0.3f));
    game.menuText_.drawText((game.dailyKey ? std::string(game.tr("TODAY: ", "HEUTE: ")) + std::to_string(game.dailyBest())
                                           : game.tr("HIGH: ", "REKORD: ") + std::to_string(game.highScore)), -0.95f, 0.69f, 0.8f, Vec3(0.6f, 0.6f, 0.6f));

    // Pace rival (rival.h): green when ahead, red when behind.
    float comboShift = 0.0f;
    if (!game.tutorialActive && !game.dailyKey && !game.runTotals.skip) {
        const Rival::Entry* r = game.rival();
        const int cleared = game.waveComplete ? game.wave : std::max(0, game.wave - 1);
        const Rival::Gap g = Rival::gap(r, game.runTotals.pace, cleared);
        const std::string rl = Rival::line(r, g, game.german);
        if (!rl.empty()) {
            const Vec3 c = g.kind == Rival::Gap::AHEAD_OF_START ? Vec3(0.6f, 0.6f, 0.6f)
                         : Rival::ahead(g) ? Vec3(0.3f, 1.0f, 0.45f) : Vec3(1.0f, 0.4f, 0.35f);
            game.menuText_.drawText(rl, -0.95f, 0.63f, 0.7f, c);
            comboShift = -0.06f;
        }
    }

    game.hudGroupEnd();
    if (game.missions.kind != Missions::NONE && !game.tutorialActive && !game.waveComplete)
        game.menuText_.drawTextCentered(Missions::text(game.missions.kind, game.loadout == Loadout::GHOST, game.german) + "  " + Missions::progressText(game.missions),
                                        0.70f, 0.5f, Vec3(0.75f, 0.65f, 0.25f));
    if (!game.tutorialActive) game.hudGroup(-0.97f, 0.97f);

    // Multiplier display with timer bar
    if (game.scoreMultiplier > 1) {
        Vec3 multColor(1.0f, 0.5f, 0.0f);
        std::string multStr = "x" + std::to_string(game.scoreMultiplier) + " COMBO!";
        game.menuText_.drawText(multStr, -0.95f, 0.605f + comboShift, 1.1f, multColor);
        
        // Combo timer bar
        float barWidth = 0.2f;
        float barHeight = 0.01f;
        float barX = -0.95f;
        float barY = 0.58f + comboShift;
        float comboPct = game.multiplierTimer / game.multiplierDecay;
        
        Vertex barBg[] = {
            Vertex(Vec3(barX, barY, 0), Vec3(0.1f, 0.1f, 0.1f)),
            Vertex(Vec3(barX + barWidth, barY, 0), Vec3(0.1f, 0.1f, 0.1f)),
            Vertex(Vec3(barX + barWidth, barY + barHeight, 0), Vec3(0.1f, 0.1f, 0.1f)),
            Vertex(Vec3(barX, barY + barHeight, 0), Vec3(0.1f, 0.1f, 0.1f)),
        };
        game.renderer_->drawLineLoop(barBg, 4, Vec3(0.1f, 0.1f, 0.1f));
        
        if (comboPct > 0.0f) {
            Vertex barFill[] = {
                Vertex(Vec3(barX, barY, 0), multColor),
                Vertex(Vec3(barX + barWidth * comboPct, barY, 0), multColor),
                Vertex(Vec3(barX + barWidth * comboPct, barY + barHeight, 0), multColor),
                Vertex(Vec3(barX, barY + barHeight, 0), multColor),
            };
            game.renderer_->drawLineLoop(barFill, 4, multColor);
        }
    }

    game.hudGroupEnd();

    // Damage boost and streak: right-aligned under the minimap (they were
    // drawn over by it).
    game.hudGroup(0.97f, 0.97f);
    const float underMap = 0.97f - 320.0f / (float)game.renderer_->getHeight() - 0.09f;
    if (game.damageBoostTimer > 0.0f) {
        std::string boostStr = std::string(game.tr("DMG BOOST X1.5: ", "SCHADEN X1.5: ")) + std::to_string((int)ceilf(game.damageBoostTimer)) + "S";
        game.menuText_.drawText(boostStr, 0.97f - game.menuText_.getTextWidth(boostStr, 0.8f), underMap, 0.8f, Vec3(1.0f, 0.3f, 0.0f));
    }
    
    // Kill streak display
    if (game.killStreak >= 3) {
        Vec3 streakColor(1.0f, 0.8f, 0.0f);
        std::string streakStr = std::to_string(game.killStreak) + game.tr(" STREAK!", "ER-SERIE!");
        game.menuText_.drawText(streakStr, 0.97f - game.menuText_.getTextWidth(streakStr, 0.9f), underMap - 0.07f, 0.9f, streakColor);
    }

    // Weapon indicator
    game.hudGroup(0.97f, -0.97f);
    Vec3 weaponColor;
    const char* weaponName;
    switch (game.currentWeapon) {
        case WeaponType::RAILGUN:
            weaponColor = Vec3(0.0f, 1.0f, 1.0f);
            weaponName = game.zoomed() ? "RAILGUN [ZOOM]" : "RAILGUN";
            break;
        case WeaponType::LIGHTNING_GUN:
            weaponColor = Vec3(0.5f, 0.7f, 1.0f);
            weaponName = "LIGHTNING";
            break;
        case WeaponType::PLASMA_RIFLE:
            weaponColor = Vec3(1.0f, 0.5f, 0.0f);
            weaponName = "PLASMA";
            break;
        case WeaponType::GHOST_SNIPER:
            weaponColor = Vec3(0.3f, 0.7f, 1.0f);
            weaponName = game.adsHeld ? "GHOST SNIPER [ADS]" : "GHOST SNIPER";
            break;
        default:
            weaponColor = Vec3(1.0f, 1.0f, 1.0f);
            weaponName = "UNKNOWN";
            break;
    }
    // Right-aligned: these strings are long and used to run off-screen.
    game.menuText_.drawText(weaponName, 0.97f - game.menuText_.getTextWidth(weaponName, 1.0f), -0.9f, 1.0f, weaponColor);

    const auto pad = [&](int slot) { return std::string(game.padLabel(slot)); };
    if (game.loadout == Loadout::GHOST) {
        const std::string ctrl = game.padHints ? pad(PadCombat::SPECIAL1) + ":SCAN  " + pad(PadCombat::SPECIAL2) + ":EMP  " +
                                                     pad(PadCombat::SPECIAL3) + ":NUKE  " + pad(PadCombat::SPECIAL4) + game.tr(":CLOAK  ", ":TARNUNG  ") +
                                                     pad(PadCombat::ALT) + game.tr(":ADS", ":ZOOM")
                                               : game.tr("GHOST  G:SCAN  H:EMP  N:NUKE  J:CLOAK  RMB:ADS", "G:SCAN  H:EMP  N:NUKE  J:TARNUNG  RMT:ZOOM");
        game.menuText_.drawText(ctrl, 0.97f - game.menuText_.getTextWidth(ctrl, 0.65f), -0.95f, 0.65f, Vec3(0.35f, 0.55f, 0.7f));
    } else {
        const std::string ctrl = game.padHints ? PadCombat::weaponLabel(game.padBinds, game.german) + game.tr(": WEAPON  ", ": WAFFE  ") +
                                                     pad(PadCombat::SPECIAL1) + "/" + pad(PadCombat::SPECIAL2) + "/" + pad(PadCombat::SPECIAL3) +
                                                     game.tr(": SPECIALS", ": SPEZIAL")
                                               : game.tr("1: RAIL  2: LIGHT  3: PLASMA  RMB: ZOOM/BEAM  E/R/F: SPECIALS", "1: RAIL  2: BLITZ  3: PLASMA  RMT: ZOOM/STRAHL  E/R/F: SPEZIAL");
        game.menuText_.drawText(ctrl, 0.97f - game.menuText_.getTextWidth(ctrl, 0.7f), -0.95f, 0.7f, Vec3(0.4f, 0.4f, 0.5f));
    }

    // Minimap (oben rechts)
    game.hudGroup(0.97f, 0.97f);
    renderMinimap(game);
    game.hudGroupEnd();

    // Specials Cooldown-Anzeige
    renderSpecialsHUD(game);

    // Kill Feed
    if (!game.tutorialActive && game.loadout == Loadout::ARENA) game.hudGroup(-0.97f, 0.97f);
    renderKillFeed(game);
    game.hudGroupEnd();

    // Damage Numbers
    renderDamageNumbers(game);

    // Boss warning (caps reach y + 0.11 at scale 1.5: 0.95 cut them off)
    bool hasBoss = false;
    for (const auto& bot : game.bots) {
        if (bot.alive && bot.botType == 4) {
            hasBoss = true;
            break;
        }
    }
    if (hasBoss) {
        // Moved right when the texts on the left reach the middle.
        const char* boss = "!!! BOSS !!!";
        const float mid = game.largeHud || game.stakesWave > 0 || Missions::percent(game.missions) > 0 ? 0.24f : 0.0f;
        game.menuText_.drawText(boss, mid - 0.5f * game.menuText_.getTextWidth(boss, 1.5f), 0.86f, 1.5f, Vec3(1.0f, 0.2f, 0.0f));
    }

    if (game.nukeInboundTimer > 0.0f) {
        char nbuf[16];
        snprintf(nbuf, sizeof(nbuf), "%d", (int)ceilf(game.nukeInboundTimer));
        game.menuText_.drawTextCentered(nbuf, 0.25f, 3.0f, Vec3(1.0f, 0.15f, 0.05f));
        game.menuText_.drawTextCentered(game.tr("NUCLEAR STRIKE", "NUKLEARSCHLAG"), 0.12f, 1.4f, Vec3(1.0f, 0.3f, 0.1f));
    } else if (game.nukePaintTimer > 0.0f) {
        game.menuText_.drawTextCentered(game.tr("DESIGNATING - STAND STILL", "MARKIERE - STILLSTEHEN"), 0.18f, 1.1f, Vec3(1.0f, 0.4f, 0.15f));
    }

    // Wave announcement
    if (game.waveAnnounceTimer > 0.0f) {
        float alpha = (game.waveAnnounceTimer > 1.0f) ? 1.0f : game.waveAnnounceTimer / 1.0f;
        Vec3 announceColor = (game.wave % 5 == 0) ? Vec3(1.0f, 0.2f, 0.0f) : Vec3(0.0f, 1.0f, 0.5f);
        announceColor = announceColor * alpha;
        game.menuText_.drawTextCentered(game.tr("WAVE ", "WELLE ") + std::to_string(game.wave), 0.0f, 2.0f, announceColor);
        if (game.wave % 5 == 0) {
            game.menuText_.drawTextCentered(std::string(bossKindName(bossKindForWave(game.wave))) + game.tr(" INCOMING!", " KOMMT!"),
                                            -0.15f, 1.5f, Vec3(1.0f, 0.5f, 0.0f) * alpha);
        }

        if (game.dailyKey && game.wave == 1) {
            const Daily::Rule& r = game.dailyRule();
            game.menuText_.drawTextCentered(game.tr(r.name, r.nameDe), 0.30f, 1.3f, Vec3(1.0f, 0.8f, 0.2f) * alpha);
            game.menuText_.drawTextCentered(game.dailyText(game.dailyKey), 0.22f, 0.7f, Vec3(0.8f, 0.75f, 0.6f) * alpha);
        }

        // Show active modifiers
        const std::string mods = ModifierLine(game.modifierState, game.german);
        if (!mods.empty())
            game.menuText_.drawTextCentered(mods, -0.25f, 1.5f, Vec3(0.8f, 0.6f, 1.0f) * alpha);

        // Show synergy name
        const char* synName = GetSynergyName(game.modifierState, game.german);
        if (synName && synName[0]) {
            Vec3 synColor = IsAntiSynergy(game.modifierState)
                ? Vec3(1.0f, 0.4f, 0.4f) * alpha
                : Vec3(1.0f, 0.8f, 0.4f) * alpha;
            game.menuText_.drawTextCentered(synName, -0.35f, 1.5f, synColor);
        }
    }

    // What a stealth bot is, in the first waves that have one
    if (game.stealthHintTimer > 0.0f && !game.waveComplete && !game.gameOver) {
        const float alpha = fminf(1.0f, game.stealthHintTimer);
        std::string how = game.tr("DARK, FAST, NO WARNING SOUND", "DUNKEL, SCHNELL, OHNE WARNTON");
        if (game.loadout == Loadout::GHOST) {
            const std::string key = game.padHints ? game.padLabel(PadCombat::SPECIAL1)
                                                  : SDL_GetScancodeName(game.binds[Game::BIND_SCAN]);
            how = game.tr("SEE-THROUGH, FAST - ", "DURCHSICHTIG, SCHNELL - ") + key +
                  game.tr(": SCAN SHOWS THEM", ": SCAN ZEIGT SIE");
        }
        game.menuText_.drawTextCentered(game.tr("STEALTH BOT", "TARN-BOT"), -0.50f, 1.2f, Vec3(0.55f, 0.6f, 1.0f) * alpha);
        game.menuText_.drawTextCentered(how, -0.58f, 0.8f, Vec3(0.75f, 0.78f, 0.9f) * alpha);
    }

    // Fusion announcement (timer set in Game::nextWave on detection).
    // Before this, fusion name/description only reached the console
    // printf in nextWave — invisible during a windowed run.
    if (game.fusionDisplayTimer > 0.0f && game.currentFusion != WaveFusion::NONE) {
        const FusionEffect* fusion = getFusionEffect(game.currentFusion);
        float alpha = (game.fusionDisplayTimer > 1.0f) ? 1.0f : game.fusionDisplayTimer;
        Vec3 fusionColor = Vec3(1.0f, 0.85f, 0.2f) * alpha;
        game.menuText_.drawTextCentered(std::string("FUSION: ") + game.tr(fusion->name, fusion->nameDe),
                                    0.33f, 1.2f, fusionColor);
        game.menuText_.drawTextCentered(game.tr(fusion->description, fusion->descriptionDe), 0.22f, 1.0f, fusionColor * 0.85f);
    }

    // Wave complete message area
    if (game.waveComplete && !game.gameOver) {
        Vec3 msgColor(0.0f, 1.0f, 0.5f);
        game.menuText_.drawTextCentered(game.tr("WAVE CLEARED!", "WELLE GESCHAFFT!"), 0.05f, 1.5f, msgColor);
        game.menuText_.drawTextCentered(game.hint("TAB: NEXT WAVE", "TAB: NÄCHSTE WELLE", "START: NEXT WAVE", "START: NÄCHSTE WELLE"), -0.05f, 0.8f, Vec3(0.5f, 0.5f, 0.5f));
    }

    // Game over message area
    if (game.gameOver) {
        Vec3 goColor(1.0f, 0.2f, 0.2f);
        game.menuText_.drawTextCentered("GAME OVER", 0.05f, 1.8f, goColor);
        game.menuText_.drawTextCentered(game.hint("SPACE: RETRY", "LEERTASTE: NOCHMAL", "START: RETRY", "START: NOCHMAL"), -0.05f, 0.8f, Vec3(0.5f, 0.5f, 0.5f));
    }

    // Perf overlay (F1 toggle): live metrics from PerfProfiler,
    // which records every frame in the game loop.
    if (game.showPerfOverlay && PerfProfiler::getFrameCount() > 0) {
        const auto& fm = PerfProfiler::getLastFrame();
        char l1[64], l2[64], l3[64];
        snprintf(l1, sizeof(l1), "FPS %.0f  WORK %.2f MS", fm.fps, fm.totalMs);
        snprintf(l2, sizeof(l2), "GAME %.2f  RENDER %.2f MS", fm.gameLogicMs, fm.renderMs);
        snprintf(l3, sizeof(l3), "DRAWS %u  TRIS %u", fm.drawCalls, fm.triangleCount);
        Vertex panel[] = {
            Vertex(Vec3(-0.42f, 0.79f, 0), Vec3(0.02f, 0.03f, 0.07f)),
            Vertex(Vec3(0.42f, 0.79f, 0), Vec3(0.02f, 0.03f, 0.07f)),
            Vertex(Vec3(0.42f, 0.97f, 0), Vec3(0.02f, 0.03f, 0.07f)),
            Vertex(Vec3(-0.42f, 0.97f, 0), Vec3(0.02f, 0.03f, 0.07f)),
        };
        game.renderer_->drawQuad(panel);
        Vec3 pc(0.4f, 0.9f, 1.0f);
        game.menuText_.drawTextCentered(l1, 0.905f, 0.6f, pc);
        game.menuText_.drawTextCentered(l2, 0.855f, 0.6f, pc);
        game.menuText_.drawTextCentered(l3, 0.805f, 0.6f, pc);
    }
}
