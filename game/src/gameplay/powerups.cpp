// powerups.cpp - Power-up system implementation for neon arena prototype
#include "gameplay/powerups.h"
#include <algorithm>

void spawnPowerUp(Game& game, Vec3 pos, int type) {
    PowerUp pu;
    pu.pos = pos;
    pu.type = type;
    pu.life = 15.0f;  // 15 seconds to collect
    pu.rotation = 0;
    game.powerUps.push_back(pu);
}

void updatePowerUps(float dt, Game& game) {
    for (auto& pu : game.powerUps) {
        pu.life -= dt;
        pu.rotation += dt * 2.0f;
    }
    game.powerUps.erase(
        std::remove_if(game.powerUps.begin(), game.powerUps.end(),
            [](const PowerUp& p) { return p.life <= 0.0f; }),
        game.powerUps.end());
}

void renderPowerUps(Game& game) {
    for (const auto& pu : game.powerUps) {
        float pulse = 1.0f + sinf(pu.rotation * 3.0f) * 0.2f;
        float alpha = pu.life / 15.0f;
        Vec3 color;
        switch (pu.type) {
            case 0: color = Vec3(0.0f, 1.0f, 0.3f); break;  // Health - green
            case 1: color = Vec3(1.0f, 0.8f, 0.0f); break;  // Score - gold
            case 2: color = Vec3(1.0f, 0.3f, 0.0f); break;  // Damage - red
            default: color = Vec3(1.0f, 1.0f, 1.0f); break;
        }
        color = color * alpha;

        // Draw as spinning diamond
        float s = 0.3f * pulse;
        float h = s * 1.5f;
        Vec3 top(pu.pos.x, pu.pos.y + h, pu.pos.z);
        Vec3 bottom(pu.pos.x, pu.pos.y - h, pu.pos.z);
        Vec3 right(pu.pos.x + s, pu.pos.y, pu.pos.z);
        Vec3 left(pu.pos.x - s, pu.pos.y, pu.pos.z);
        Vec3 front(pu.pos.x, pu.pos.y, pu.pos.z + s);
        Vec3 back(pu.pos.x, pu.pos.y, pu.pos.z - s);

        Vertex tri1[] = { Vertex(top, color), Vertex(right, color), Vertex(front, color) };
        game.renderer_->drawLineLoop(tri1, 3, color);
        Vertex tri2[] = { Vertex(top, color), Vertex(front, color), Vertex(left, color) };
        game.renderer_->drawLineLoop(tri2, 3, color);
        Vertex tri3[] = { Vertex(bottom, color), Vertex(right, color), Vertex(front, color) };
        game.renderer_->drawLineLoop(tri3, 3, color);
        Vertex tri4[] = { Vertex(bottom, color), Vertex(front, color), Vertex(left, color) };
        game.renderer_->drawLineLoop(tri4, 3, color);
    }
}

void collectPowerUp(Game& game, int index) {
    if (index < 0 || index >= (int)game.powerUps.size()) return;
    PowerUp pu = game.powerUps[index];
    switch (pu.type) {
        case 0:  // Health
            game.player.health = game.maxHealth;
            break;
        case 1:  // Score bonus
            addScore(game, 500);
            break;
        case 2:  // Damage boost
            game.damageBoostTimer = DAMAGE_BOOST_DURATION;
            break;
    }
    if (g_audio) g_audio->playPowerUp();
    game.powerUps.erase(game.powerUps.begin() + index);
}

// ---------------------------------------------------------------------------
// Map mode pickups
// ---------------------------------------------------------------------------

void updateMapItems(float dt, Game& game) {
    game.itemSpin += dt;
    if (game.pickupMsgTimer > 0.0f) game.pickupMsgTimer -= dt;
    if (!game.mapArena || game.mapItems.empty()) return;
    MapItems::update(game.mapItems, dt);
    if (game.player.health <= 0.0f) return;

    // Specials of the current kit: weapons take time off, the quad clears.
    float* cds[4] = {nullptr, nullptr, nullptr, nullptr};
    if (game.loadout == Loadout::GHOST) {
        cds[0] = &game.scannerCooldown; cds[1] = &game.empCooldown;
        cds[2] = &game.nukeCooldown; cds[3] = &game.cloakCooldown;
    } else {
        cds[0] = &game.nuclearBlastCooldown; cds[1] = &game.timeSlowCooldown;
        cds[2] = &game.shieldCooldown;
    }
    MapItems::Player p;
    p.health = game.player.health;
    p.maxHealth = game.maxHealth;
    p.armor = game.armor;
    for (float* c : cds) if (c && *c > 0.0f) p.hasCooldowns = true;
    const int i = MapItems::pickUp(game.mapItems, game.playerBody.feet, p);
    if (i < 0) return;
    const MapItems::Kind k = game.mapItems[(size_t)i].kind;
    game.player.health = p.health;
    game.armor = p.armor;
    for (float* c : cds) {
        if (!c) continue;
        if (k == MapItems::Kind::Quad) *c = 0.0f;
        else if (k == MapItems::Kind::Weapon) *c = fmaxf(0.0f, *c - MapItems::WEAPON_RECHARGE);
    }
    game.pickupMsg = MapItems::pickupText(k, game.german);
    game.pickupMsgTimer = 1.6f;
    if (g_audio) g_audio->playPowerUp();
}

void renderMapItems(Game& game) {
    if (!game.mapArena) return;
    const float spin = game.itemSpin;
    for (const auto& it : game.mapItems) {
        const Vec3 base = it.pos;
        // Floor ring: bright when the item is there, dim while it respawns
        // (so the spots are learnt).
        Vec3 col;
        float size = 0.35f;
        switch (it.kind) {
        case MapItems::Kind::HealthSmall: col = Vec3(0.3f, 1.0f, 0.4f); size = 0.22f; break;
        case MapItems::Kind::Health: col = Vec3(0.2f, 1.0f, 0.3f); size = 0.32f; break;
        case MapItems::Kind::HealthLarge: col = Vec3(1.0f, 0.6f, 0.1f); size = 0.4f; break;
        case MapItems::Kind::HealthMega: col = Vec3(0.2f, 0.5f, 1.0f); size = 0.5f; break;
        case MapItems::Kind::ArmorShard: col = Vec3(1.0f, 0.9f, 0.2f); size = 0.2f; break;
        case MapItems::Kind::ArmorCombat: col = Vec3(1.0f, 0.85f, 0.1f); size = 0.4f; break;
        case MapItems::Kind::ArmorBody: col = Vec3(1.0f, 0.25f, 0.2f); size = 0.48f; break;
        case MapItems::Kind::Weapon: col = Vec3(0.0f, 0.9f, 1.0f); size = 0.35f; break;
        case MapItems::Kind::Quad: col = Vec3(1.0f, 0.2f, 1.0f); size = 0.5f; break;
        }
        const bool up = it.available();
        const Vec3 ringCol = up ? col * 0.8f : col * 0.18f;
        Vertex ring[16];
        for (int s = 0; s < 16; s++) {
            const float a = (float)s / 16.0f * 6.2831853f;
            ring[s] = Vertex(Vec3(base.x + cosf(a) * 0.6f, base.y + 0.03f, base.z + sinf(a) * 0.6f), ringCol);
        }
        game.renderer_->drawLineLoop(ring, 16, ringCol);
        if (!up) continue;

        // The item: spinning, bobbing outline above the ring.
        const float cy = base.y + 0.75f + sinf(spin * 2.0f + base.x) * 0.08f;
        const float ca = cosf(spin * 1.5f), sa = sinf(spin * 1.5f);
        auto P = [&](float u, float v) {  // u along the spinning axis, v up
            return Vec3(base.x + ca * u, cy + v, base.z + sa * u);
        };
        if (MapItems::isHealth(it.kind)) {
            const float a = size, b = size * 0.35f;  // plus sign
            Vec3 pts[12] = {P(-b, a), P(b, a), P(b, b), P(a, b), P(a, -b), P(b, -b),
                            P(b, -a), P(-b, -a), P(-b, -b), P(-a, -b), P(-a, b), P(-b, b)};
            Vertex v[12];
            for (int s = 0; s < 12; s++) v[s] = Vertex(pts[s], col);
            game.renderer_->drawLineLoop(v, 12, col);
        } else if (MapItems::isArmor(it.kind)) {
            const float a = size;  // shield: flat top, pointed bottom
            Vec3 pts[6] = {P(-a, a * 0.8f), P(a, a * 0.8f), P(a, 0.0f), P(a * 0.5f, -a * 0.7f),
                           P(0.0f, -a), P(-a * 0.5f, -a * 0.7f)};
            Vertex v[7];
            for (int s = 0; s < 6; s++) v[s] = Vertex(pts[s], col);
            v[6] = Vertex(P(-a, 0.0f), col);
            game.renderer_->drawLineLoop(v, 7, col);
        } else {
            // Weapon / quad: a diamond, outline plus its cross section.
            const float a = size;
            Vertex d[4] = {Vertex(P(0, a * 1.4f), col), Vertex(P(a, 0), col),
                           Vertex(P(0, -a * 1.4f), col), Vertex(P(-a, 0), col)};
            game.renderer_->drawLineLoop(d, 4, col);
            Vertex e[4] = {Vertex(Vec3(base.x, cy + a * 1.4f, base.z), col),
                           Vertex(Vec3(base.x - sa * a, cy, base.z + ca * a), col),
                           Vertex(Vec3(base.x, cy - a * 1.4f, base.z), col),
                           Vertex(Vec3(base.x + sa * a, cy, base.z - ca * a), col)};
            game.renderer_->drawLineLoop(e, 4, col);
        }
    }
}
