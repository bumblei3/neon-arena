// hud.cpp - HUD rendering functions implementation
#include <cctype>
#include "ui/shop_rows.h"
#include "ui/hud.h"
#include "gameplay/unlocks.h"
#include "gameplay/overclock_text.h"
#include "gameplay/weapon_spec.h"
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
        if (game.loadout == Loadout::GHOST && bot.botType == 5 && !bot.ghostMarked) continue;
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
    float chSize = (game.loadout == Loadout::GHOST && game.adsHeld) ? 0.015f : 0.03f;
    float chPulse = (game.hitFeedbackTimer > 0.0f) ? 1.5f + sinf(game.hitFeedbackTimer * 20.0f) * 0.3f : 1.0f;
    chSize *= chPulse;
    Vec3 chColor(0.0f, 1.0f, 0.8f);
    if (game.loadout == Loadout::GHOST) {
        chColor = Vec3(0.3f, 0.75f, 1.0f);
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

    game.hudGroupEnd();
    if (game.missions.kind != Missions::NONE && !game.tutorialActive && !game.waveComplete)
        game.menuText_.drawTextCentered(Missions::text(game.missions.kind, game.loadout == Loadout::GHOST, game.german) + "  " + Missions::progressText(game.missions),
                                        0.70f, 0.5f, Vec3(0.75f, 0.65f, 0.25f));
    if (!game.tutorialActive) game.hudGroup(-0.97f, 0.97f);

    // Multiplier display with timer bar
    if (game.scoreMultiplier > 1) {
        Vec3 multColor(1.0f, 0.5f, 0.0f);
        std::string multStr = "x" + std::to_string(game.scoreMultiplier) + " COMBO!";
        game.menuText_.drawText(multStr, -0.95f, 0.605f, 1.1f, multColor);
        
        // Combo timer bar
        float barWidth = 0.2f;
        float barHeight = 0.01f;
        float barX = -0.95f;
        float barY = 0.58f;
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
            weaponName = "RAILGUN";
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

    if (game.loadout == Loadout::GHOST) {
        const std::string ctrl = game.padHints ? game.tr("X:SCAN  Y:EMP  RB:NUKE  LB:CLOAK  LT:ADS", "X:SCAN  Y:EMP  RB:NUKE  LB:TARNUNG  LT:ZOOM")
                                               : game.tr("GHOST  G:SCAN  H:EMP  N:NUKE  J:CLOAK  RMB:ADS", "G:SCAN  H:EMP  N:NUKE  J:TARNUNG  RMT:ZOOM");
        game.menuText_.drawText(ctrl, 0.97f - game.menuText_.getTextWidth(ctrl, 0.65f), -0.95f, 0.65f, Vec3(0.35f, 0.55f, 0.7f));
    } else {
        const std::string ctrl = game.padHints ? game.tr("D-PAD: WEAPON  X/Y/RB: SPECIALS", "KREUZ: WAFFE  X/Y/RB: SPEZIAL")
                                               : game.tr("1: RAIL  2: LIGHT  3: PLASMA  E/R/F: SPECIALS", "1: RAIL  2: BLITZ  3: PLASMA  E/R/F: SPEZIAL");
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
        game.menuText_.drawTextCentered(game.hint("TAB: NEXT WAVE", "TAB: NAECHSTE WELLE", "START: NEXT WAVE", "START: NAECHSTE WELLE"), -0.05f, 0.8f, Vec3(0.5f, 0.5f, 0.5f));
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

void resetUpgrades(Game& game) {
    game.upgradePoints = 0;
    game.railgunLevel = 1;
    game.lightningLevel = 1;
    // Range follows the level: it used to keep a past run's upgrades.
    game.lightningRange = ArenaWeapons::lightningRange(1);
    game.healthLevel = 1;
    game.speedLevel = 1;
    game.showUpgradeMenu = false;
    game.upgradeSelection = 0;
    // Back to the values of a fresh run: upgrades and overclocks change
    // these, and a second run in one session used to start with the
    // first run's max health, speed, plasma rate, chains and shield.
    game.maxHealth = game.baseMaxHealth();
    game.playerSpeed = DEFAULT_PLAYER_SPEED;
    game.plasmaFireRate = ArenaWeapons::PLASMA_COOLDOWN;
    game.lightningChainCount = ArenaWeapons::LIGHTNING_CHAINS;
    game.shieldMaxCooldown = ArenaWeapons::SHIELD_COOLDOWN;
    game.stakesNext = game.stakesWave = game.stakesBought = 0;
    game.specPath = game.specLevel = 0;
    game.specChoice = 1;
    game.dropChoice = -1;
    game.ocOffers[0] = game.ocOffers[1] = -1;
    game.shopStats = ShopStats();  // a new run drops an open shop visit
    game.moveSounds = MovementSounds();  // no footstep from the old position
    game.heartbeatT = 0.0f;
    game.lastHurtSoundTime = -1.0f;
}

void applyUpgrade(Game& game, int selection) {
    if (game.upgradePoints <= 0) return;

    bool bought = false;
    switch (selection) {
        case 0: // Railgun damage; sniper damage in a Ghost run
            if (game.railgunLevel < game.maxUpgradeLevel) {
                game.railgunLevel++;
                game.upgradePoints--;
                bought = true;
            }
            break;
        case 1: // Lightning range (Ghost has no lightning gun)
            if (game.hasLightning() && game.lightningLevel < game.maxUpgradeLevel) {
                game.lightningLevel++;
                game.lightningRange = ArenaWeapons::lightningRange(game.lightningLevel);
                game.upgradePoints--;
                bought = true;
            }
            break;
        case 2: // Max health
            if (game.healthLevel < game.maxUpgradeLevel) {
                game.healthLevel++;
                game.maxHealth += ArenaWeapons::HEALTH_PER_LEVEL;
                game.player.health = game.maxHealth;
                game.upgradePoints--;
                bought = true;
            }
            break;
        case 3: // Move speed
            if (game.speedLevel < game.maxUpgradeLevel) {
                game.speedLevel++;
                game.playerSpeed += ArenaWeapons::SPEED_PER_LEVEL;
                game.upgradePoints--;
                bought = true;
            }
            break;
        case ShopRows::SPEC:  // weapon path
            bought = game.buySpec();
            break;
        case ShopRows::HEAL:  // point sink: full health
            if (ShopRows::healUseful(game.player.health, game.maxHealth) &&
                game.upgradePoints >= ShopRows::SINK_COST) {
                game.player.health = game.maxHealth;
                game.upgradePoints -= ShopRows::SINK_COST;
                game.shopStats.bought("heal");
                bought = true;
            }
            break;
        case ShopRows::REROLL:  // point sink: two new overclock offers
            if (ShopRows::rerollUseful(game.ocEligible) && game.upgradePoints >= ShopRows::SINK_COST) {
                game.upgradePoints -= ShopRows::SINK_COST;
                game.rollOverclockOffers();
                game.shopStats.bought("reroll");
                bought = true;
            }
            break;
        case ShopRows::STAKES:  // point sink: a harder next wave for more score
            if (Stakes::canBuy(game.upgradePoints, game.stakesBought, game.stakesNext)) {
                game.upgradePoints -= Stakes::cost(game.stakesBought);
                game.stakesBought++;
                game.stakesNext++;
                game.shopStats.bought("stakes");
                bought = true;
            }
            break;
        case ShopRows::BONUS:  // point sink: more score for the rest of the run
            if (game.upgradePoints >= Missions::cost(game.missions.bought)) {
                game.upgradePoints -= Missions::cost(game.missions.bought);
                game.missions.bought++;
                game.shopStats.bought("bonus");
                bought = true;
            }
            break;
        case ShopRows::DROP: {  // point sink: remove an overclock
            const int id = game.dropChoice;
            if (!game.overclock || id < 0 || game.upgradePoints < ShopRows::DROP_COST) break;
            if (!game.overclock->removeUpgrade(game, id)) break;
            game.upgradePoints -= ShopRows::DROP_COST;
            game.shopStats.bought("drop:" + game.overclock->getUpgrades()[id].name);
            printf("Overclock: %s dropped\n", game.overclock->getUpgrades()[id].name.c_str());
            bool eligible[OverclockRules::COUNT] = {};
            game.findEligibleOverclocks(eligible);  // it can be offered again
            game.stepDropChoice(0);
            // The row is gone: not onto STAKES, a second Enter would buy it.
            if (game.dropChoice < 0) game.upgradeSelection = ShopRows::HEAL;
            bought = true;
            break;
        }
        case 4:  // the two overclock offers (overclock_rules.h)
        case 5: {
            const int id = game.ocOffers[selection - 4];
            if (id < 0 || !game.overclock) break;
            const int before = game.overclock->getLevel(id);
            game.overclock->applyUpgrade(game, id);
            bought = game.overclock->getLevel(id) > before;
            if (bought) game.shopStats.bought(game.overclock->getUpgrades()[id].name, true);
            game.stepDropChoice(0);  // the first one bought opens the DROP row
            break;
        }
    }
    if (bought && selection < 4) {
        static const char* rows[4] = {"weapon", "lightning", "health", "speed"};
        game.shopStats.bought(selection == 0 && game.loadout == Loadout::GHOST ? "sniper"
                              : selection == 0 ? "rail" : rows[selection]);
    }
    if (bought && g_audio) g_audio->playUpgrade();
}

// Move the shop selection by dir rows, wrapping. Rows 0-3: base
// upgrades; 4-5: overclock offers (when there are any). Keyboard UP/DOWN
// and the pad's d-pad both come here.
void moveUpgradeSelection(Game& game, int dir) {
    game.upgradeSelection = ShopRows::move(game.upgradeSelection, dir, game.ocOffers[0] >= 0,
                                           game.ocOffers[1] >= 0, game.dropChoice >= 0, game.specOffered());
}

// LEFT/RIGHT (keyboard, d-pad): picks the overclock in the DROP row, or
// the weapon path while none is taken.
void stepUpgradeChoice(Game& game, int dir) {
    if (game.upgradeSelection == ShopRows::DROP) game.stepDropChoice(dir);
    if (game.upgradeSelection == ShopRows::SPEC && game.specPath == 0) game.specChoice = 3 - game.specChoice;
}

void Game::leaveShop() {
    if (ShopRows::remindHeal(player.health, maxHealth, upgradePoints, upgradeSelection, healReminded)) {
        healReminded = true;
        upgradeSelection = ShopRows::HEAL;
        return;
    }
    showUpgradeMenu = false;
    nextWave();
}

void handleUpgradeInput(Game& game, SDL_Event& event) {
    if (event.key.key == SDLK_UP) moveUpgradeSelection(game, -1);
    if (event.key.key == SDLK_DOWN) moveUpgradeSelection(game, 1);
    if (event.key.key == SDLK_LEFT) stepUpgradeChoice(game, -1);
    if (event.key.key == SDLK_RIGHT) stepUpgradeChoice(game, 1);
    // TAB continues (was SPACE, which is also jump: hopping between
    // waves skipped the shop and started the next wave).
    if (event.key.key == SDLK_RETURN || event.key.key == SDLK_TAB) {
        if (event.key.key == SDLK_RETURN) {
            applyUpgrade(game, game.upgradeSelection);
        } else {
            game.leaveShop();
        }
    }
}

void renderUpgradeMenu(Game& game) {
    // Semi-transparent overlay
    Vertex overlay[] = {
        Vertex(Vec3(-0.7f, -0.9f, 0), Vec3(0, 0, 0.1f)),
        Vertex(Vec3(0.7f, -0.9f, 0), Vec3(0, 0, 0.1f)),
        Vertex(Vec3(0.7f, 0.78f, 0), Vec3(0, 0, 0.1f)),
        Vertex(Vec3(-0.7f, 0.78f, 0), Vec3(0, 0, 0.1f)),
    };
    game.renderer_->drawQuad(overlay);

    // The mission for the next waves, on a strip above the panel
    if (game.missions.kind != Missions::NONE || game.missionDoneShown) {
        const Vec3 c = game.missionDoneShown ? Vec3(0.02f, 0.12f, 0.06f) : Vec3(0.0f, 0.0f, 0.1f);
        Vertex strip[] = {Vertex(Vec3(-0.7f, 0.80f, 0), c), Vertex(Vec3(0.7f, 0.80f, 0), c), Vertex(Vec3(0.7f, 0.97f, 0), c), Vertex(Vec3(-0.7f, 0.97f, 0), c)};
        game.renderer_->drawQuad(strip);
        std::string head = game.missionDoneShown ? game.tr("MISSION DONE!   SCORE +", "AUFTRAG GESCHAFFT!   PUNKTE +") + std::to_string(Missions::percent(game.missions)) + "%"
                                                 : std::string(game.tr("MISSION FOR +10% SCORE", "AUFTRAG FUER +10% PUNKTE"));
        game.menuText_.drawTextCentered(head, 0.895f, 0.6f, game.missionDoneShown ? Vec3(0.3f, 1.0f, 0.6f) : Vec3(0.6f, 0.65f, 0.75f));
        if (game.missions.kind != Missions::NONE)
            game.menuText_.drawTextCentered((game.missionDoneShown ? std::string(game.tr("NEXT: ", "NAECHSTER: ")) : std::string()) +
                                                Missions::text(game.missions.kind, game.loadout == Loadout::GHOST, game.german) + "   " + Missions::progressText(game.missions),
                                            0.825f, 0.7f, Vec3(1.0f, 0.85f, 0.2f));
    }

    // Title
    game.menuText_.drawTextCentered("UPGRADES", 0.62f, 2.0f, Vec3(0.0f, 0.8f, 1.0f));
    game.menuText_.drawTextCentered(game.tr("POINTS: ", "PUNKTE: ") + std::to_string(game.upgradePoints), 0.53f, 1.2f, Vec3(1.0f, 0.8f, 0.0f));

    // Upgrade options
    const bool ghost = game.loadout == Loadout::GHOST;
    const char* upgradeNames[] = {
        ghost ? game.tr("SNIPER DAMAGE", "SNIPER-SCHADEN") : game.tr("RAILGUN DAMAGE", "RAILGUN-SCHADEN"),
        game.tr("LIGHTNING RANGE", "BLITZ-REICHWEITE"),
        game.tr("MAX HEALTH", "MAX. LEBEN"),
        game.tr("MOVE SPEED", "TEMPO")
    };

    // The weapon path makes it five rows in the same space.
    const bool spec = game.specOffered();
    const float baseStep = spec ? 0.078f : 0.10f;
    if (spec) {
        const bool sel = game.upgradeSelection == ShopRows::SPEC;
        const bool full = game.specLevel >= WeaponSpec::LEVELS;
        const Vec3 c = sel ? Vec3(0.4f, 0.8f, 1.0f) : Vec3(0.35f, 0.5f, 0.75f);
        const float yPos = 0.44f - 4 * baseStep;
        if (sel) {
            Vertex arrow[] = {
                Vertex(Vec3(-0.4f, yPos - 0.015f, 0), c),
                Vertex(Vec3(-0.37f, yPos, 0), c),
                Vertex(Vec3(-0.4f, yPos + 0.015f, 0), c),
            };
            game.renderer_->drawLineLoop(arrow, 3, c);
        }
        std::string name = WeaponSpec::name(ghost, game.specPath ? game.specPath : game.specChoice, game.german);
        name = game.specPath ? name + " LV " + std::to_string(game.specLevel) : (game.german ? "PFAD: " : "PATH: ") + name;
        const std::string price = full ? "MAX" : std::to_string(WeaponSpec::cost(game.specLevel)) + " PT";
        game.menuText_.drawText(name, -0.33f, yPos - 0.049f, 0.9f, c);
        game.menuText_.drawText(price, 0.62f - game.menuText_.getTextWidth(price, 0.9f), yPos - 0.049f, 0.9f, c);
    }

    for (int i = 0; i < 4; i++) {
        Vec3 itemColor = (i == game.upgradeSelection) ? Vec3(0.0f, 1.0f, 0.8f) : Vec3(0.5f, 0.5f, 0.5f);
        const bool unavailable = i == 1 && !game.hasLightning();  // Ghost runs, the rail-only day
        if (unavailable) itemColor = itemColor * 0.4f;
        float yPos = 0.44f - i * baseStep;

        // Selection arrow
        if (i == game.upgradeSelection) {
            Vertex arrow[] = {
                Vertex(Vec3(-0.4f, yPos - 0.015f, 0), itemColor),
                Vertex(Vec3(-0.37f, yPos, 0), itemColor),
                Vertex(Vec3(-0.4f, yPos + 0.015f, 0), itemColor),
            };
            game.renderer_->drawLineLoop(arrow, 3, itemColor);
        }

        // Name and level
        int level = 1;
        if (i == 0) level = game.railgunLevel;
        if (i == 1) level = game.lightningLevel;
        if (i == 2) level = game.healthLevel;
        if (i == 3) level = game.speedLevel;

        std::string levelStr = "LV " + std::to_string(level);
        if (level >= game.maxUpgradeLevel) levelStr = "MAX";
        if (unavailable) levelStr = "--";

        // Caps span y+0.025..y+0.073 at scale 1: y = yPos - 0.049 centres
        // them on the arrow. The level is right-aligned to the panel edge
        // so long names (LIGHTNING RANGE) never run into it.
        game.menuText_.drawText(upgradeNames[i], -0.33f, yPos - 0.049f, 1.0f, itemColor);
        game.menuText_.drawText(levelStr, 0.62f - game.menuText_.getTextWidth(levelStr, 1.0f),
                                yPos - 0.049f, 1.0f, itemColor);
    }

    // Point sinks (shop_rows.h): useful once the base rows are maxed.
    {
        const bool de = game.german;
        auto points = [](int n) { return std::to_string(n) + " PT"; };
        const bool haveDrop = game.dropChoice >= 0 && game.overclock;
        std::string dropName;
        if (haveDrop) {
            dropName = OverclockRules::nameText(game.dropChoice, game.overclock->getUpgrades()[game.dropChoice].name, de);
            for (char& c : dropName) c = (char)toupper((unsigned char)c);
        }
        const bool stakesFull = game.stakesNext >= Stakes::MAX_PER_WAVE;
        std::string stakesName = de ? "EINSATZ ERHOEHEN" : "RAISE THE STAKES";
        if (game.stakesNext > 0)
            stakesName += " " + std::to_string(game.stakesNext) + "/" + std::to_string(Stakes::MAX_PER_WAVE);
        const struct { int row; std::string name; bool ok; std::string cost; } sinks[5] = {
            {ShopRows::HEAL, (de ? "VOLLE HEILUNG " : "FULL HEAL ") + ShopRows::healthText(game.player.health, game.maxHealth),
             ShopRows::healUseful(game.player.health, game.maxHealth), points(ShopRows::SINK_COST)},
            {ShopRows::REROLL, de ? "NEUE ANGEBOTE" : "NEW OFFERS", ShopRows::rerollUseful(game.ocEligible),
             points(ShopRows::SINK_COST)},
            {ShopRows::STAKES, stakesName, !stakesFull, points(Stakes::cost(game.stakesBought))},
            {ShopRows::BONUS, (de ? "PUNKTE-BONUS +10%" : "SCORE BONUS +10%"), game.upgradePoints >= Missions::cost(game.missions.bought),
             points(Missions::cost(game.missions.bought))},
            {ShopRows::DROP, (de ? "WEG: " : "DROP: ") + dropName, haveDrop, points(ShopRows::DROP_COST)},
        };
        // Hurt and able to pay: FULL HEAL in red and a line at the bottom.
        const bool warnHealth = ShopRows::healthLow(game.player.health, game.maxHealth) &&
                                game.upgradePoints >= ShopRows::SINK_COST;
        for (int k = 0; k < 5; k++) {
            if (sinks[k].row == ShopRows::DROP && !haveDrop) continue;
            const bool sel = sinks[k].row == game.upgradeSelection;
            Vec3 c = sel ? Vec3(1.0f, 0.85f, 0.2f) : Vec3(0.6f, 0.55f, 0.35f);
            if (warnHealth && sinks[k].row == ShopRows::HEAL)
                c = sel ? Vec3(1.0f, 0.55f, 0.45f) : Vec3(1.0f, 0.3f, 0.25f);
            if (!sinks[k].ok) c = c * 0.4f;
            // Without offers the sinks move up into their place.
            const float yPos = (game.ocOffers[0] >= 0 ? -0.46f : -0.02f) - k * 0.066f;
            if (sel) {
                Vertex arrow[] = {
                    Vertex(Vec3(-0.4f, yPos - 0.015f, 0), c),
                    Vertex(Vec3(-0.37f, yPos, 0), c),
                    Vertex(Vec3(-0.4f, yPos + 0.015f, 0), c),
                };
                game.renderer_->drawLineLoop(arrow, 3, c);
            }
            const std::string cost = sinks[k].ok || sinks[k].row == ShopRows::BONUS ? sinks[k].cost : sinks[k].row == ShopRows::STAKES ? "MAX" : "--";
            const float costX = 0.62f - game.menuText_.getTextWidth(cost, 0.8f);
            // Long names (DROP: RAILGUN OVERCLOCK) shrink to end before the price.
            const float room = costX - 0.04f + 0.33f;
            const float width = game.menuText_.getTextWidth(sinks[k].name, 0.8f);
            const float scale = width > room ? 0.8f * room / width : 0.8f;
            game.menuText_.drawText(sinks[k].name, -0.33f, yPos - 0.04f, scale, c);
            game.menuText_.drawText(cost, costX, yPos - 0.04f, 0.8f, c);
        }
        // One line on what the selected sink does.
        std::string hint;
        if (game.upgradeSelection == ShopRows::STAKES) {
            const int lv = stakesFull ? game.stakesNext : game.stakesNext + 1;
            char buf[120];
            snprintf(buf, sizeof(buf),
                     de ? "STUFE %d: BOTS +%d%% HP, +%d%% SCHADEN, PUNKTE X%.1f"
                        : "NEXT WAVE, LEVEL %d: BOTS +%d%% HP, +%d%% DAMAGE, SCORE X%.1f", lv,
                     (int)lroundf((Stakes::healthScale(lv) - 1.0f) * 100.0f),
                     (int)lroundf((Stakes::damageScale(lv) - 1.0f) * 100.0f), Stakes::scoreScale(lv));
            hint = buf;
        } else if (game.upgradeSelection == ShopRows::BONUS) {
            hint = de ? "GILT FUER DEN REST DES RUNS, JETZT +" : "FOR THE REST OF THE RUN, NOW +";
            hint += std::to_string(Missions::percent(game.missions)) + "%";
        } else if (game.upgradeSelection == ShopRows::DROP && haveDrop) {
            std::string bug = OverclockRules::bugNameText(game.dropChoice, game.overclock->getUpgrades()[game.dropChoice].bugName, de);
            for (char& c : bug) c = (char)toupper((unsigned char)c);
            hint = (de ? "LINKS/RECHTS: WAHL   OHNE BONUS UND OHNE " : "LEFT/RIGHT: CHOOSE   LOSES THE BUFF AND ") + bug;
        }
        Vec3 hintColor(1.0f, 0.85f, 0.2f);
        if (spec && game.upgradeSelection == ShopRows::SPEC) {
            const bool full = game.specLevel >= WeaponSpec::LEVELS;
            const std::string what = WeaponSpec::text(ghost, game.specPath ? game.specPath : game.specChoice,
                                                      full ? game.specLevel : game.specLevel + 1, de);
            hint = (game.specPath ? std::string() : std::string(de ? "LINKS/RECHTS: WAHL   " : "LEFT/RIGHT: CHOOSE   ")) + what;
            hintColor = Vec3(0.4f, 0.8f, 1.0f);
        }
        if (warnHealth && game.healReminded && game.upgradeSelection == ShopRows::HEAL) {
            hint = game.padHints ? (de ? "WENIG LEBEN: A HEILT, START GEHT TROTZDEM WEITER" : "LOW HEALTH: A HEALS, START GOES ON ANYWAY")
                                 : (de ? "WENIG LEBEN: ENTER HEILT, TAB GEHT TROTZDEM WEITER" : "LOW HEALTH: ENTER HEALS, TAB GOES ON ANYWAY");
            hintColor = Vec3(1.0f, 0.3f, 0.25f);
        }
        if (hint.empty() && warnHealth) {
            hint = de ? "WENIG LEBEN: VOLLE HEILUNG KOSTET 1 PUNKT" : "LOW HEALTH: FULL HEAL COSTS 1 POINT";
            hintColor = Vec3(1.0f, 0.3f, 0.25f);
        }
        if (hint.empty() && spec && game.specPath == 0 && WeaponSpec::canBuy(game.upgradePoints, 0)) {
            hint = de ? "NEU: WAFFEN-PFAD WAEHLEN, NUR EINER PRO RUN" : "NEW: TAKE A WEAPON PATH, ONLY ONE PER RUN";
            hintColor = Vec3(0.4f, 0.8f, 1.0f);
        }
        if (!hint.empty())
            game.menuText_.drawTextCentered(hint, -0.80f, 0.5f, hintColor);
    }

    // Overclock offers: a buff with a drawback, one point a level.
    if (game.ocOffers[0] >= 0 && game.overclock) {
        // Header with how many of this loadout's overclocks are unlocked.
        int pool = 0, open = 0;
        for (int i = 0; i < OverclockRules::COUNT; i++) {
            if (!OverclockRules::availableFor(i, game.loadout == Loadout::GHOST)) continue;
            pool++;
            open += Unlocks::isUnlocked(i, game.achievementProgress) ? 1 : 0;
        }
        game.menuText_.drawTextCentered("OVERCLOCK  " + std::to_string(open) + "/" + std::to_string(pool),
                                        -0.01f, 0.8f, Vec3(1.0f, 0.3f, 0.9f));
        const auto& defs = game.overclock->getUpgrades();
        auto upper = [](std::string t) {
            for (char& c : t) c = (char)toupper((unsigned char)c);
            return t;
        };
        for (int k = 0; k < 2; k++) {
            const int id = game.ocOffers[k];
            if (id < 0 || id >= (int)defs.size()) continue;
            const int row = 4 + k;
            const bool sel = row == game.upgradeSelection;
            const Vec3 c = sel ? Vec3(1.0f, 0.4f, 0.95f) : Vec3(0.55f, 0.4f, 0.55f);
            const float yPos = -0.06f - k * 0.19f;
            if (sel) {
                Vertex arrow[] = {
                    Vertex(Vec3(-0.4f, yPos - 0.015f, 0), c),
                    Vertex(Vec3(-0.37f, yPos, 0), c),
                    Vertex(Vec3(-0.4f, yPos + 0.015f, 0), c),
                };
                game.renderer_->drawLineLoop(arrow, 3, c);
            }
            const int lv = game.overclock->getLevel(id);
            std::string lvStr = lv >= defs[id].maxLevel ? "MAX" : "LV " + std::to_string(lv);
            // The lines give the totals at the level a purchase leads to.
            const int buy = lv < defs[id].maxLevel ? lv + 1 : lv;
            // Scale 0.8: the longest name (RAILGUN OVERCLOCK) ends clear of LV.
            game.menuText_.drawText(upper(OverclockRules::nameText(id, defs[id].name, game.german)), -0.33f, yPos - 0.04f, 0.8f, c);
            game.menuText_.drawText(lvStr, 0.62f - game.menuText_.getTextWidth(lvStr, 0.8f),
                                    yPos - 0.04f, 0.8f, c);
            const float dim = sel ? 1.0f : 0.65f;
            game.menuText_.drawText(upper(OverclockRules::buffText(id, buy, game.german)), -0.33f, yPos - 0.10f, 0.5f,
                                    Vec3(0.3f, 1.0f, 0.5f) * dim);
            game.menuText_.drawText(upper(OverclockRules::bugNameText(id, defs[id].bugName, game.german)) + ": " + upper(OverclockRules::bugText(id, buy, game.german)),
                                    -0.33f, yPos - 0.145f, 0.5f, Vec3(1.0f, 0.35f, 0.3f) * dim);
        }
    }

    // Controls
    game.menuText_.drawTextCentered(game.hint("UP/DOWN: SELECT  ENTER: BUY  TAB: NEXT WAVE", "HOCH/RUNTER: WAHL  ENTER: KAUFEN  TAB: WEITER",
                                              "D-PAD: SELECT  A: BUY  START: NEXT WAVE", "KREUZ: WAHL  A: KAUFEN  START: WEITER"),
                                    -0.875f, 0.6f, Vec3(0.3f, 0.3f, 0.4f));

    game.present();
}
