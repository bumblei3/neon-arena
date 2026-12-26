// game_map.cpp - loading and choosing maps, placing the player on one
#include "world/map_picks.h"
#include "core/game.h"
#include <cstring>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <algorithm>

bool Game::loadMap(const std::string& name) {
    MapArena* m = new MapArena();
    if (!m->load(name, findOaPk3s())) {
        delete m;
        return false;
    }
    if (mapArena) { mapArena->shutdown(); delete mapArena; }
    mapArena = m;
    // The flat-arena clamps (player, bots, AI targets) use +-arenaSize;
    // the map's extent makes them a no-op. Cover blocks stay off.
    baseArenaSize = arenaSize = m->extent();
    coverBlocks.clear();
    placePlayerOnMap();
    return true;
}

void Game::unloadMap() {
    if (!mapArena) return;
    mapArena->shutdown();
    delete mapArena;
    mapArena = nullptr;
    mapItems.clear();
    baseArenaSize = arenaSize = 40.0f;  // flat-arena default (game.h)
    player.pos = Vec3(0, playerHeight, 0);
}

bool Game::useMap(const std::string& name) {
    if (name.empty()) {
        unloadMap();
        return true;
    }
    if (mapArena && mapArena->name() == name) return true;
    // Parsing + the walk graph take 20 ms - 1.5 s: show it instead of a
    // frozen menu.
    renderLoading(name);
    if (loadMap(name)) return true;
    unloadMap();
    return false;
}

bool Game::applyMapChoice() {
    mapStatus.clear();
    if (useMap(chosenMap)) return true;
    mapStatus = std::string(tr("MAP FAILED: ", "KARTE FEHLGESCHLAGEN: ")) + mapChoiceLabel(chosenMap, german);
    fprintf(stderr, "map %s failed to load, back to the flat arena\n", chosenMap.c_str());
    chosenMap.clear();
    saveOptions();
    return false;
}

void Game::findMaps() {
    if (mapList.empty()) mapList = MapPicks::sorted(MapArena::listMaps(findOaPk3s()));
}

void Game::openMapSelect() {
    findMaps();
    mapSelection = 0;
    for (size_t i = 0; i < mapList.size(); i++)
        if (mapList[i] == chosenMap) mapSelection = (int)i + 1;
    state = GameState::MAP_SELECT;
}

void Game::handleMapSelectKey(SDL_Event& event) {
    const int rows = (int)mapList.size() + 1;  // row 0: flat arena
    auto move = [&](int d) {
        mapSelection = std::clamp(mapSelection + d, 0, rows - 1);
        if (g_audio) g_audio->playMenuClick();
    };
    switch (event.key.key) {
    case SDLK_UP: case SDLK_W: move(-1); break;
    case SDLK_DOWN: case SDLK_S: move(1); break;
    case SDLK_PAGEUP: move(-10); break;
    case SDLK_PAGEDOWN: move(10); break;
    case SDLK_HOME: move(-rows); break;
    case SDLK_END: move(rows); break;
    case SDLK_RETURN: case SDLK_SPACE:
        if (event.key.repeat) break;
        chosenMap = mapSelection == 0 ? std::string() : mapList[(size_t)mapSelection - 1];
        mapStatus.clear();
        saveOptions();
        if (g_audio) g_audio->playMenuClick();
        state = GameState::MENU;
        updateMenuItems();
        break;
    case SDLK_N:
        if (event.key.repeat) break;
        mapNeon = !mapNeon;
        saveOptions();
        if (g_audio) g_audio->playMenuClick();
        break;
    case SDLK_ESCAPE:
        if (event.key.repeat) break;
        state = GameState::MENU;
        updateMenuItems();
        break;
    default: break;
    }
}

void Game::placePlayerOnMap() {
    if (!mapArena) return;
    float yaw = 0.0f;
    playerBody = MapBody();
    steppedOff = false;
    underwater = Underwater::State();
    eyeLiquid = 0;
    playerBody.feet = mapArena->playerSpawn(yaw);
    player.pos = playerBody.feet + Vec3(0, playerHeight, 0);
    player.yaw = yaw;
    player.pitch = 0.0f;
    playerVy = 0.0f;
    playerGrounded = true;
    haveSafeFeet = false;
    safeFeetT = 0.0f;
}

void Game::returnFromPit() {
    if (!mapArena) return;
    const Vec3 at = safeFeet;
    if (!haveSafeFeet || mapArena->collision().bodyBlocked(at + Vec3(0, 0.05f, 0)) || mapArena->overPit(at)) {
        placePlayerOnMap();
        return;
    }
    playerBody = MapBody();
    steppedOff = false;
    underwater = Underwater::State();
    eyeLiquid = 0;
    playerBody.feet = at;
    player.pos = at + Vec3(0, playerHeight, 0);
    playerVy = 0.0f;
    playerGrounded = true;
}

// A continued run. Doors and lifts are at rest again, so a place can be in
// a wall now: a spawn point instead. Everybody settles onto the floor.
void Game::placeSavedBodies() {
    const MapCollision& col = mapArena->collision();
    if (!savedGround || col.bodyBlocked(playerBody.feet + Vec3(0, 0.05f, 0))) {
        const float yaw = player.yaw, pitch = player.pitch;
        placePlayerOnMap();
        if (savedGround) { player.yaw = yaw; player.pitch = pitch; }
    }
    player.pos = playerBody.feet + Vec3(0, playerHeight, 0);
    int moved = 0;
    for (size_t i = 0; i < bots.size(); i++) {
        Entity& b = bots[i];
        b.body = MapBody();
        b.nav = NavAgent();
        if (!b.alive) continue;
        b.pos.y = b.groundY;
        if (!savedGround || col.bodyBlocked(b.pos + Vec3(0, 0.05f, 0))) {
            b.pos = mapArena->botSpawn(player.pos, (int)i);
            moved++;
        }
    }
    printf("Continue: on %s, %d bots at a spawn point\n", mapArena->name().c_str(), moved);
}

bool Game::viewMapItem(int n, bool onIt) {
    if (!mapArena || n < 0 || n >= (int)mapItems.size()) return false;
    const Vec3 at = mapItems[(size_t)n].pos;
    Vec3 feet = at;
    bool found = onIt;
    for (int d = 0; d < 16 && !found; d++) {
        const float a = (float)d / 16.0f * 6.2831853f;
        Vec3 f = at + Vec3(cosf(a) * 3.5f, 0.5f, sinf(a) * 3.5f);
        const MapCollision& col = mapArena->collision();
        if (!col.settle(f, 2.0f) || col.bodyBlocked(f)) continue;
        if (col.trace(f + Vec3(0, playerHeight, 0), at + Vec3(0, 0.75f, 0)) < 1.0f) continue;
        feet = f;
        found = true;
    }
    if (!found) return false;
    playerBody = MapBody();
    steppedOff = false;
    playerBody.feet = feet;
    playerBody.placed = true;
    playerBody.grounded = true;
    player.pos = feet + Vec3(0, playerHeight, 0);
    if (!onIt) {
        const float dx = at.x - feet.x, dz = at.z - feet.z;
        player.yaw = atan2f(dx, -dz);  // forward = (sin yaw, -cos yaw)
        player.pitch = 0.25f;  // a little down, onto the item
    }
    return true;
}

bool Game::dropIntoHurtZone(int n) {
    if (!mapArena || n < 0 || (size_t)n >= mapArena->hurtZones().size()) return false;
    const MapHurtZone& z = mapArena->hurtZones()[(size_t)n];
    playerBody = MapBody();
    steppedOff = false;
    playerBody.feet = Vec3((z.lo.x + z.hi.x) * 0.5f, z.hi.y + 1.0f, (z.lo.z + z.hi.z) * 0.5f);
    playerBody.placed = true;
    player.pos = playerBody.feet + Vec3(0, playerHeight, 0);
    printf("Map: hurt zone %d (dmg %d%s) of %zu, dropping in\n", n, z.dmg, z.slow ? ", slow" : "",
           mapArena->hurtZones().size());
    return true;
}

bool Game::viewMapLiquid(int n, bool inIt) {
    if (!mapArena) return false;
    const MapCollision& col = mapArena->collision();
    if (n < 0 || (size_t)n >= col.liquidCount()) return false;
    float lo[3], hi[3];
    int kind = 0;
    col.liquidBoundsQ((size_t)n, lo, hi, kind);
    const Vec3 at = mapQToGame((lo[0] + hi[0]) * 0.5f, (lo[1] + hi[1]) * 0.5f, hi[2]);
    Vec3 feet;
    bool found = false;
    if (inIt) {
        feet = at + Vec3(0, 0.5f, 0);
        found = col.settle(feet, (hi[2] - lo[2]) / MAP_Q_PER_UNIT + 1.0f, true) && !col.bodyBlocked(feet);
    }
    for (int r = 3; r <= 12 && !inIt && !found; r += 3) {
        for (int d = 0; d < 16 && !found; d++) {
            const float a = (float)d / 16.0f * 6.2831853f;
            Vec3 f = at + Vec3(cosf(a) * (float)r, 2.0f, sinf(a) * (float)r);
            if (!col.settle(f, 4.0f) || col.bodyBlocked(f) || col.waterLevel(f) > 0) continue;
            if (col.trace(f + Vec3(0, playerHeight, 0), at + Vec3(0, 0.1f, 0)) < 1.0f) continue;
            feet = f;
            found = true;
        }
    }
    if (!found) return false;
    playerBody = MapBody();
    steppedOff = false;
    playerBody.feet = feet;
    playerBody.placed = true;
    playerBody.grounded = true;
    playerBody.floating = inIt;
    player.pos = feet + Vec3(0, playerHeight, 0);
    if (!inIt) {
        const float dx = at.x - feet.x, dz = at.z - feet.z;
        player.yaw = atan2f(dx, -dz);
        player.pitch = 0.35f;
    }
    return true;
}

bool Game::viewMapMover(int n, bool onIt) {
    if (!mapArena) return false;
    const auto& ms = mapArena->movers().movers();
    if (n < 0 || n >= (int)ms.size()) return false;
    float lo[3], hi[3];
    ms[(size_t)n].boundsQ(lo, hi);
    const Vec3 at = mapQToGame((lo[0] + hi[0]) * 0.5f, (lo[1] + hi[1]) * 0.5f, (lo[2] + hi[2]) * 0.5f);
    const MapCollision& col = mapArena->collision();
    Vec3 feet;
    bool found = false;
    if (onIt) {
        feet = mapQToGame((lo[0] + hi[0]) * 0.5f, (lo[1] + hi[1]) * 0.5f, hi[2] + 1.0f);
        found = col.settle(feet, 1.0f);
    }
    const float half = 0.5f * std::max(hi[0] - lo[0], hi[1] - lo[1]) / MAP_Q_PER_UNIT;
    const int model = ms[(size_t)n].model;
    // Beside its bottom, then its top; 3 units off, then closer, then farther.
    for (int k = 0; k < 96 && !found; k++) {
        const float a = (float)(k % 16) / 16.0f * 6.2831853f;
        const float y = ((k / 16) % 2 == 0 ? lo[2] : hi[2]) / MAP_Q_PER_UNIT + 0.5f;
        const float reach = half + (k < 32 ? 3.0f : (k < 64 ? 1.5f : 5.0f));
        Vec3 f(at.x + cosf(a) * reach, y, at.z + sinf(a) * reach);
        if (!col.settle(f, 4.0f) || col.bodyBlocked(f)) continue;
        int hit = -1;
        if (col.trace(f + Vec3(0, playerHeight, 0), at, &hit) < 0.98f && hit != model) continue;
        feet = f;
        found = true;
    }
    if (!found) return false;
    playerBody = MapBody();
    steppedOff = false;
    playerBody.feet = feet;
    playerBody.placed = true;
    playerBody.grounded = true;
    player.pos = feet + Vec3(0, playerHeight, 0);
    const float dx = at.x - feet.x, dz = at.z - feet.z;
    if (dx * dx + dz * dz > 1e-4f) player.yaw = atan2f(dx, -dz);
    player.pitch = onIt ? 0.0f : 0.15f;
    return true;
}

void Game::updateMapMovers(float dt) {
    // Doors and lifts move first, so the walks below see them where they
    // are this frame. Moved bodies take their entity along: player and
    // bot moves fold any gap between pos and feet back in as a nudge.
    std::vector<MapArena::MoverBody> bodies;
    bodies.push_back({&playerBody, true, &player.yaw});
    std::vector<Entity*> owners;
    for (auto& bot : bots)
        if (bot.alive && bot.body.placed) { bodies.push_back({&bot.body, false}); owners.push_back(&bot); }
    std::vector<Vec3> before;
    for (const auto& b : bodies) before.push_back(b.body->feet);
    if (!mapArena->updateMovers(dt, bodies)) return;
    for (size_t i = 0; i < bodies.size(); i++) {
        const Vec3 d = bodies[i].body->feet - before[i];
        if (d.x == 0.0f && d.y == 0.0f && d.z == 0.0f) continue;
        Vec3& pos = i == 0 ? player.pos : owners[i - 1]->pos;
        pos.x += d.x;
        pos.z += d.z;
        if (i == 0) pos.y += d.y;  // the eye rides along, no stair easing
        else owners[i - 1]->groundY = bodies[i].body->feet.y;
    }
}
