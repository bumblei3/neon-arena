// game.cpp - Game logic implementation with wave survival gameplay
#include "gameplay/overclock_text.h"
#include "ui/hud_space.h"
#include "world/map_picks.h"
#include "core/game.h"
#include "core/frame_pacing.h"
#include "gameplay/overclock_rules.h"
#include "ui/shop_rows.h"
#include "input/gamepad.h"
#include "gameplay/unlocks.h"
#include "ai/bot_spawn_helpers.h"
#include "core/user_paths.h"
#include "core/config.h"
#include "gameplay/weapons.h"
#include "ai/bots.h"
#include "gameplay/score.h"
#include "gameplay/powerups.h"
#include "gameplay/specials.h"
#include "ui/hud.h"
#include "core/perf_profiler.h"
#include "ai/last_bots.h"
#include "gameplay/wave_editor.h"
#include "gameplay/balancing.h"
#include "ui/menu_system.h"
#include "render/md3.h"
#include "render/screenshot.h"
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

// options.cfg key names per BindAction (order must match Game::BindAction)
static const char* const BIND_KEYS[] = {
    "bind_fwd", "bind_back", "bind_left", "bind_right",
    "bind_w1", "bind_w2", "bind_w3",
    "bind_scan", "bind_emp", "bind_nuke", "bind_cloak",
    "bind_blast", "bind_slow", "bind_shield"
};

void Game::resetBinds() {
    const SDL_Scancode defaults[BIND_COUNT] = {
        SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_A, SDL_SCANCODE_D,
        SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3,
        SDL_SCANCODE_G, SDL_SCANCODE_H, SDL_SCANCODE_I, SDL_SCANCODE_J,
        SDL_SCANCODE_E, SDL_SCANCODE_R, SDL_SCANCODE_F
    };
    for (int i = 0; i < BIND_COUNT; i++) binds[i] = defaults[i];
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

void Game::placePlayerOnMap() {
    if (!mapArena) return;
    float yaw = 0.0f;
    playerBody = MapBody();
    underwater = Underwater::State();
    eyeLiquid = 0;
    playerBody.feet = mapArena->playerSpawn(yaw);
    player.pos = playerBody.feet + Vec3(0, playerHeight, 0);
    player.yaw = yaw;
    player.pitch = 0.0f;
    playerVy = 0.0f;
    playerGrounded = true;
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
    playerBody.feet = feet;
    playerBody.placed = true;
    playerBody.grounded = true;
    player.pos = feet + Vec3(0, playerHeight, 0);
    const float dx = at.x - feet.x, dz = at.z - feet.z;
    if (dx * dx + dz * dz > 1e-4f) player.yaw = atan2f(dx, -dz);
    player.pitch = onIt ? 0.0f : 0.15f;
    return true;
}

void Game::loadOptions() {
    FILE* f = fopen(UserPaths::file("neon-prototype-options.cfg").c_str(), "r");
    if (f) {
        // Line-based: fscanf("%s %f") stopped at the first non-number
        // value, and arena_map holds a map name.
        char line[160], key[32], val[96];
        while (fgets(line, sizeof(line), f)) {
            if (sscanf(line, "%31s %95s", key, val) != 2) continue;
            if (strcmp(key, "arena_map") == 0) {
                chosenMap = strcmp(val, "-") == 0 ? std::string() : std::string(val);
                continue;
            }
            float value = strtof(val, nullptr);
            if (strcmp(key, "sensitivity") == 0) {
                mouseSensitivity = fmaxf(MIN_MOUSE_SENSITIVITY, fminf(MAX_MOUSE_SENSITIVITY, value));
            } else if (strcmp(key, "bloom") == 0) {
                bloomIntensity = fmaxf(0.0f, fminf(2.0f, value));
            } else if (strcmp(key, "sfx_volume") == 0) {
                sfxVolume = fmaxf(0.0f, fminf(1.0f, value));
            } else if (strcmp(key, "music_volume") == 0) {
                musicVolume = fmaxf(0.0f, fminf(1.0f, value));
            } else if (strcmp(key, "invert_y") == 0) {
                invertY = value > 0.5f;
            } else if (strcmp(key, "lang_de") == 0) {
                german = value > 0.5f;
            } else if (strcmp(key, "ads_toggle") == 0) {
                adsToggle = value > 0.5f;
            } else if (strcmp(key, "pad_deadzone") == 0) {
                padDeadzone = (int)fmaxf(0.0f, fminf(16000.0f, value));
            } else if (strcmp(key, "pad_look") == 0) {
                padLookScale = fmaxf(0.3f, fminf(3.0f, value));
            } else if (strcmp(key, "fov_scale") == 0) {
                fovScale = fmaxf(0.8f, fminf(1.5f, value));
            } else if (strcmp(key, "map_neon") == 0) {
                mapNeon = value > 0.5f;
            } else if (strcmp(key, "color_aid") == 0) {
                colorAid = ColorAid::sanitize((int)value);
            } else if (strcmp(key, "large_hud") == 0) {
                largeHud = value > 0.5f;
            } else if (strcmp(key, "reduced_effects") == 0) {
                reducedEffects = value > 0.5f;
            } else if (strcmp(key, "fullscreen") == 0) {
                fullscreen = value > 0.5f;
            } else if (strcmp(key, "fps_cap") == 0) {
                fpsCap = sanitizeFpsCap((int)value);
            } else if (strcmp(key, "difficulty") == 0) {
                difficulty = (int)difficultyFromInt((int)value);
            } else {
                for (int i = 0; i < BIND_COUNT; i++) {
                    if (strcmp(key, BIND_KEYS[i]) == 0) {
                        int sc = (int)value;
                        if (sc >= 0 && sc < SDL_SCANCODE_COUNT) binds[i] = (SDL_Scancode)sc;
                        break;
                    }
                }
            }
        }
        fclose(f);
    }
    GamepadInput::get().deadzone = padDeadzone;
    applyAudioOptions();
    if (fullscreen && window_) SDL_SetWindowFullscreen(window_, true);
}

void Game::setFullscreen(bool on) {
    fullscreen = on;
    // mode stays NULL: borderless fullscreen at desktop resolution (no
    // mode switch). The size change arrives as WINDOW_PIXEL_SIZE_CHANGED
    // and resizes the render targets in InputSystem::pollEvents.
    if (window_) SDL_SetWindowFullscreen(window_, on);
    saveOptions();
}

void Game::saveOptions() {
    FILE* f = fopen(UserPaths::file("neon-prototype-options.cfg").c_str(), "w");
    if (!f) return;
    fprintf(f, "sensitivity %.5f\n", mouseSensitivity);
    fprintf(f, "bloom %.2f\n", bloomIntensity);
    fprintf(f, "sfx_volume %.2f\n", sfxVolume);
    fprintf(f, "music_volume %.2f\n", musicVolume);
    fprintf(f, "invert_y %.0f\n", invertY ? 1.0f : 0.0f);
    fprintf(f, "lang_de %.0f\n", german ? 1.0f : 0.0f);
    fprintf(f, "ads_toggle %.0f\n", adsToggle ? 1.0f : 0.0f);
    fprintf(f, "pad_deadzone %.0f\n", (float)padDeadzone);
    fprintf(f, "pad_look %.2f\n", padLookScale);
    for (int i = 0; i < BIND_COUNT; i++)
        fprintf(f, "%s %.0f\n", BIND_KEYS[i], (float)binds[i]);
    fprintf(f, "fov_scale %.2f\n", fovScale);
    fprintf(f, "fullscreen %.0f\n", fullscreen ? 1.0f : 0.0f);
    fprintf(f, "fps_cap %d\n", fpsCap);
    fprintf(f, "difficulty %d\n", difficulty);
    fprintf(f, "arena_map %s\n", chosenMap.empty() ? "-" : chosenMap.c_str());
    fprintf(f, "color_aid %d\n", colorAid);
    fprintf(f, "large_hud %.0f\n", largeHud ? 1.0f : 0.0f);
    fprintf(f, "reduced_effects %.0f\n", reducedEffects ? 1.0f : 0.0f);
    fprintf(f, "map_neon %.0f\n", mapNeon ? 1.0f : 0.0f);
    fclose(f);
}

void Game::applyAudioOptions() {
    if (g_audio) g_audio->setCategoryVolume(AudioCategory::SFX, sfxVolume);
    if (g_music) g_music->setVolume(musicVolume);
}

bool Game::init(SDL_Window* window) {
    window_ = window;
    loadOptions();
    dailyResults = Daily::load(UserPaths::file("daily.dat"));
    pastRuns = RunResults::load(UserPaths::file("runs.dat"));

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

void Game::startNewRun(Loadout kit) {
    resetGame();
    beginRun(kit);
}

void Game::beginRun(Loadout kit) {
    if (dailyKey) {
        maxHealth = player.health = baseMaxHealth();
        upgradePoints = dailyRule().startPoints;
    }
    loadout = kit;
    adsHeld = false;
    if (kit == Loadout::GHOST) {
        currentWeapon = WeaponType::GHOST_SNIPER;
        ghostEnergy = GhostRules::ENERGY_START;
    } else {
        currentWeapon = WeaponType::RAILGUN;
        ghostEnergy = 0.0f;
    }
    state = GameState::PLAYING;
    SDL_SetWindowRelativeMouseMode(window_, true);
    nextWave();
}

void Game::openDaily() {
    dailyPageKey = Daily::today();
    state = GameState::DAILY;
}

void Game::startDaily(int key) {
    const Daily::Rule& r = Daily::ruleOf(key);
    // The flat arena or the map of the day; chosenMap is kept.
    const std::string map = dailyMap(key);
    if (!useMap(map)) fprintf(stderr, "map %s failed to load, daily on the flat arena\n", map.c_str());
    resetGame();
    dailyKey = key;
    dailyOffset = Daily::dayNumber(key);
    printf("Daily challenge %d: %s%s%s\n", key, r.key, mapArena ? " on " : "", mapArena ? mapArena->name().c_str() : "");
    beginRun(r.ghost ? Loadout::GHOST : Loadout::ARENA);
}

std::string Game::dailyMap(int key) {
    if (!Daily::ruleOf(key).onMap) return "";
    findMaps();
    return MapPicks::turn(Daily::ruleRound(key), mapList);
}

std::string Game::dailyText(int key) {
    const Daily::Rule& r = Daily::ruleOf(key);
    if (!r.onMap) return tr(r.text, r.textDe);
    const std::string map = dailyMap(key);
    if (map.empty()) return tr("NO MAPS FOUND: FLAT ARENA", "KEINE KARTEN GEFUNDEN: FLACHE ARENA");
    return mapChoiceLabel(map, german);
}

ModifierPlan Game::modifierPlan() const {
    ModifierPlan p;
    if (!dailyKey) return p;
    p.firstWave = dailyRule().modsFrom;
    p.twoFrom = dailyRule().twoModsFrom;
    if (dailyRule().lowGravity) p.always = MOD_LOWGRAV;
    return p;
}

int Game::dailyBest() const {
    const Daily::Result* r = Daily::find(dailyResults, dailyKey);
    return std::max(score, r ? r->score : 0);
}

void Game::stampRun(RunResults::Run& r) const {
    r.loadout = loadout == Loadout::GHOST ? 1 : 0;
    r.difficulty = difficulty;
    r.waves = waveComplete ? wave : std::max(0, wave - 1);
    r.score = score;
    r.kills = kills;
}

// The run is dropped for another one or the program ends. One in the flat
// arena with a savegame can still go on (the menu removes the save before
// a new run); a map run cannot.
void Game::leaveRun() {
    if (runTotals.onMap || !SavegameManager::exists()) endRun(false);
}

void Game::endRun(bool died) {
    if (runTotals.over) return;
    stampRun(runTotals);
    if (runTotals.waves > 0) saveHighScore(*this);  // was written on death only
    if (dailyKey || tutorialActive) runTotals.skip = 1;
    runWavesBefore = RunResults::wavesBefore(pastRuns, runTotals);
    keepRun(runTotals, died);
}

void Game::keepRun(RunResults::Run& r, bool died) {
    if (!RunResults::record(pastRuns, r, died)) return;
    if (!RunResults::save(pastRuns, UserPaths::file("runs.dat"))) printf("Runs: could not write runs.dat\n");
    printf("Run ended: %d waves, score %d, %s (%zu in the list)\n", r.waves, r.score, died ? "died" : "left", pastRuns.size());
}

void Game::recordDaily() {
    if (!dailyKey || dailyRecorded) return;
    dailyRecorded = true;
    const int cleared = waveComplete ? wave : std::max(0, wave - 1);
    dailyNewBest = Daily::record(dailyResults, dailyKey, score, cleared);
    if (!Daily::save(dailyResults, UserPaths::file("daily.dat"))) printf("Daily: could not write daily.dat\n");
    printf("Daily %d: score %d, waves %d%s\n", dailyKey, score, cleared, dailyNewBest ? " (best of the day)" : "");
}

void Game::startTutorial() {
    unloadMap();   // the tutorial runs on the flat arena; chosenMap is kept
    resetGame();
    loadout = Loadout::ARENA;
    adsHeld = false;
    currentWeapon = WeaponType::RAILGUN;
    ghostEnergy = 0.0f;
    bots.clear();
    waveComplete = false;
    tutorialActive = true;
    tutorial = Tutorial::State();
    tutPrevYaw = player.yaw;
    tutPrevPitch = player.pitch;
    tutPrevPos = player.pos;
    tutPrevHealth = player.health;
    state = GameState::PLAYING;
    SDL_SetWindowRelativeMouseMode(window_, true);
    printf("Tutorial: started\n");
}

void Game::tutorialSkipTo(int stepNumber) {
    if (!tutorialActive) return;
    int i = stepNumber - 1;
    if (i < 0) i = 0;
    if (i > (int)Tutorial::Step::Done) i = (int)Tutorial::Step::Done;
    Tutorial::Frame f;
    f.railKills = railKillsTotal;
    f.lightningKills = lightningKillsTotal;
    f.kills = kills;
    f.specialsUsed = specialsUsed;
    spawnTutorialBot(tutorial.skipTo((Tutorial::Step)i, f));
}

Tutorial::Keys Game::tutorialKeys() const {
    auto name = [&](int b) {
        const char* n = SDL_GetScancodeName(binds[b]);
        return std::string(n && *n ? n : "?");
    };
    Tutorial::Keys k;
    k.pad = padHints;
    k.move = name(BIND_MOVE_FWD) + " " + name(BIND_MOVE_LEFT) + " " + name(BIND_MOVE_BACK) + " " +
             name(BIND_MOVE_RIGHT);
    k.weapon1 = name(BIND_WEAPON_1);
    k.weapon2 = name(BIND_WEAPON_2);
    k.blast = name(BIND_BLAST);
    k.slow = name(BIND_SLOW);
    k.shield = name(BIND_SHIELD);
    if (padHints) {
        k.move = tr("THE LEFT STICK", "DEM LINKEN STICK");
        k.jump = "B";
        k.weapon1 = k.weapon2 = tr("D-PAD", "STEUERKREUZ");
        k.blast = PadCombat::specialLabel(0);
        k.slow = PadCombat::specialLabel(1);
        k.shield = PadCombat::specialLabel(2);
    }
    return k;
}

void Game::updateTutorial(float dt) {
    // No death in the tutorial: the attacker can hurt, not end the run.
    if (player.health < 25.0f) player.health = 25.0f;

    Tutorial::Frame f;
    f.lookDelta = fabsf(player.yaw - tutPrevYaw) + fabsf(player.pitch - tutPrevPitch);
    const float mx = player.pos.x - tutPrevPos.x, mz = player.pos.z - tutPrevPos.z;
    f.moveDelta = sqrtf(mx * mx + mz * mz);
    f.airborne = !playerGrounded;
    f.railKills = railKillsTotal;
    f.lightningKills = lightningKillsTotal;
    f.kills = kills;
    for (const auto& b : bots) if (b.alive) { f.botsAlive = true; break; }
    f.tookHit = player.health < tutPrevHealth - 0.01f;
    f.specialsUsed = specialsUsed;

    const Tutorial::Step before = tutorial.step;
    const bool wasCleared = tutorial.cleared > 0.0f;
    spawnTutorialBot(tutorial.update(f, dt));
    if (tutorial.step != before && !tutorial.done())  // Done is "complete", not step 8/7
        printf("Tutorial: step %d/%d\n", tutorial.number(), Tutorial::STEP_COUNT);
    if (!wasCleared && tutorial.cleared > 0.0f && g_audio) g_audio->playPowerUp();  // step done
    if (tutorial.done() && before != Tutorial::Step::Done) printf("Tutorial: complete\n");

    tutPrevYaw = player.yaw;
    tutPrevPitch = player.pitch;
    tutPrevPos = player.pos;
    tutPrevHealth = player.health;
}

void Game::spawnTutorialBot(Tutorial::Action action) {
    if (action == Tutorial::Action::None) return;
    // Forward on the ground (forward = (sin yaw, -cos yaw)).
    const float fx = sinf(player.yaw), fz = -cosf(player.yaw);
    float dist = 14.0f;
    bool standing = true;
    if (action == Tutorial::Action::SpawnLightningTarget) dist = 6.0f;
    if (action == Tutorial::Action::SpawnAttackerBehind) { dist = -7.0f; standing = false; }
    Entity bot;
    const float lim = arenaSize * 0.9f;
    bot.pos = Vec3(fmaxf(-lim, fminf(lim, player.pos.x + fx * dist)), 0.5f,
                   fmaxf(-lim, fminf(lim, player.pos.z + fz * dist)));
    bot.yaw = 0;
    bot.pitch = 0;
    bot.alive = true;
    bot.type = 1;
    bot.botType = 0;  // melee
    float health, speed;
    getBalancedBotStats(1, 0, health, speed);
    bot.health = health;
    bot.moveSpeed = standing ? 0.0f : speed;  // targets stand still
    initBotAI(bot);
    bots.push_back(bot);
}

void Game::handleMenuInput(SDL_Event& event) {
    menuSystem.handleInput(*this, event);
}

void Game::resetGame() {
    missions = Missions::State();
    missionDoneShown = false;
    waveShots0 = waveHits0 = 0;
    currentFusion = WaveFusion::NONE;  // a run left in a fusion wave kept it
    fusionTime = 0.0f;
    finishWaveStats("quit");  // a run abandoned mid-wave
    leaveRun();
    runTotals = RunResults::Run();
    recordDaily();
    clearDaily();
    gameOver = false;
    wave = 0;
    score = 0;
    kills = 0;
    killStreak = 0;
    player.health = DEFAULT_MAX_HEALTH;
    player.alive = true;
    hitDirs.clear();
    shake.clear();
    shockRings.clear();
    killmarkerTimer = 0.0f;
    padHeld.sprint = padHeld.crouch = false;
    lastHit = DeathCause::LastHit();
    tutorialActive = false;
    tutorial = Tutorial::State();
    mapItems = mapArena ? mapArena->items() : std::vector<MapItems::Item>();  // all back
    armor = 0.0f;
    pickupMsgTimer = 0.0f;
    railKillsTotal = lightningKillsTotal = specialsUsed = 0;
    player.pos = Vec3(0, playerHeight, 0);
    playerVy = 0.0f;
    playerGrounded = true;
    if (mapArena) placePlayerOnMap();
    waveComplete = true;
    waveBreak = 0;
    projectiles.clear();
    particles.clear();
    resetUpgrades(*this);
    if (overclock) overclock->reset();
    if (echoSystem) echoSystem->reset();
    // Reset ghost mode
    loadout = Loadout::ARENA;
    currentWeapon = WeaponType::RAILGUN;
    adsHeld = false;
    ghostEnergy = 0.0f;
    ghostCooldown = 0.0f;
    ghostComboCount = 0;
    ghostComboTimer = 0.0f;
    ghostAmbushActive = false;
    ghostAmbushTimer = 0.0f;
    cloakTimer = 0.0f;
    cloakCooldown = 0.0f;
    scannerCooldown = 0.0f;
    empCooldown = 0.0f;
    nukeCooldown = 0.0f;
    scannerTimer = 0.0f;
    empTimer = 0.0f;
    nukePaintTimer = 0.0f;
    nukeInboundTimer = 0.0f;
    nukeFlashTimer = 0.0f;
    detectorSwarmTimer = 0.0f;
    comboBonusDamage = 1.0f;
    lastKnownPlayerX = 0.0f;
    lastKnownPlayerZ = 0.0f;
    for (auto& b : bots) {
        b.ghostMarked = 0;
        b.ghostMarkTimer = 0.0f;
    }
    // Reset bug effects
    railMissDamage = 0.0f;
    railMissOwed = 0.0f;
    plasmaOverheatPenalty = 0.0f;
    lightningBacklashChance = 0.0f;
    shieldCrashChance = 0.0f;
    chainBlastLevel = 0;
    chainBlastHurtsPlayer = false;
    scoreMultiplierFloat = 1.0f;
    scoreDecayRate = 0.0f;
    phaseFireLock = 0.0f;
    phaseShiftKills = 0;
    phaseShiftTimer = 0.0f;
    tookDamageThisRun = false;
    runWeaponMask = 0;
    runBossKills = 0;
    recentKillTimes.clear();
    railDamageMult = 1.0f;
    plasmaHeat = 0.0f;
    scoreLeakCarry = 0.0f;
    ocOffers[0] = ocOffers[1] = -1;
    ocUnlockedAtRunStart = Unlocks::unlockedMask(achievementProgress);
    if (g_music) g_music->playScene(MusicScene::MENU);
}

void Game::update(float dt) {
    if (state == GameState::MENU || state == GameState::MAP_SELECT) {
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
            addKillFeed(*this, tr("ECHO STUN", "ECHO BETAEUBT"), Vec3(0.4f, 0.9f, 1.0f));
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

float Game::bossHealthShare(const Entity& bot) const {
    float full = bot.spawnHealth;
    if (full <= 0.0f) {  // loaded from a save
        getBotMaxHealth(wave, bot.botType, full);
        full *= botHealthScale();
    }
    return bot.health / full;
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

void Game::offerMission(int nextWave) {
    if (!Missions::needsNew(missions, nextWave)) return;
    Daily::Rng rnd = drawRng(200 + nextWave);
    Missions::assign(missions, (unsigned)rnd(), nextWave, loadout == Loadout::GHOST, railOnly());
    printf("Mission: %s\n", Missions::text(missions.kind, loadout == Loadout::GHOST, false).c_str());
}

// Advancing a mission clears it; what is left is to say so.
void Game::missionDone() {
    missionDoneShown = true;
    pickupMsg = std::string(tr("MISSION DONE: SCORE ", "AUFTRAG GESCHAFFT: PUNKTE ")) + "+" + std::to_string(Missions::percent(missions)) + "%";
    pickupMsgTimer = 3.0f;
    if (g_audio) g_audio->playAchievement();
    printf("Mission done: %d in this run, score +%d%%\n", missions.done, Missions::percent(missions));
}

void Game::checkWaveComplete() {
    bool anyAlive = false;
    for (auto& bot : bots) {
        if (bot.alive) { anyAlive = true; break; }
    }
    if (anyAlive || bots.empty()) return;

    waveComplete = true;
    if (!tutorialActive) {
        Missions::Wave w;
        w.hurt = tookDamageThisWave;
        w.seconds = fusionTime;
        RunResults::aimed(runTotals, w.shots, w.hits);
        w.shots -= waveShots0;
        w.hits -= waveHits0;
        w.ghost = loadout == Loadout::GHOST;
        if (Missions::onWaveClear(missions, w)) missionDone();
        offerMission(wave + 1);  // shown in the shop, to plan for
    }
    finishWaveStats("cleared");
    // Top health up to half (arena_weapons.h).
    if (player.health > 0) player.health = ArenaWeapons::healthAfterWaveClear(player.health, maxHealth);
    waveBreak = 0;
    killStreak = 0;
    if (echoSystem) echoSystem->stopRecording();
    score += (int)(wave * 100 * ModifierPointsScale(modifierState) * Stakes::scoreScale(stakesWave) * Missions::scoreScale(missions) * dailyScoreScale());
    score += FusionBonusPoints(currentFusion); // fusion clear bonus
    raiseHighScore(*this);  // only kills did: the bonus was missing from HIGH
    upgradePoints += ArenaWeapons::upgradePointsForWave(wave) * ModifierPointsScale(modifierState);
    showUpgradeMenu = true;
    rollOverclockOffers();
    openShopStats();
    {
        AchievementSystem::WaveEvent e;
        e.wave = wave;
        e.runTimeSec = gameTime;
        e.tookDamageThisWave = tookDamageThisWave;
        e.tookDamageThisRun = tookDamageThisRun;
        e.runBossKills = runBossKills;
        e.score = score;
        e.allUpgradesMaxed = railgunLevel >= maxUpgradeLevel && healthLevel >= maxUpgradeLevel &&
                             speedLevel >= maxUpgradeLevel &&
                             (loadout == Loadout::GHOST || lightningLevel >= maxUpgradeLevel);
        e.runWeaponMask = runWeaponMask;
        e.fusion = (int)currentFusion;
        if (!tutorialActive) AchievementSystem::recordWaveClear(achievementProgress, e);
        saveAchievements();
    }
    if (wave % 5 == 0) {  // the boss bonus is part of upgradePointsForWave
        printf("BOSS KILLED! Wave %d cleared! Score: %d\n", wave, score);
    } else {
        printf("Wave %d cleared! Score: %d\n", wave, score);
    }
}

void Game::checkPlayerDeath() {
    if (player.health > 0) return;
    bool wasGameOver = gameOver;

    if (!wasGameOver) waveStats.down();
    gameOver = true;
    saveHighScore(*this);
    recordDaily();
    if (!wasGameOver) endRun(true);
    saveAchievements();
    printf("Game Over! Waves survived: %d, Kills: %d\n", wave - 1, kills);

    if (gameOver && !wasGameOver && g_audio) g_audio->playGameOver();
}

void Game::updateMapMovers(float dt) {
    // Doors and lifts move first, so the walks below see them where they
    // are this frame. Moved bodies take their entity along: player and
    // bot moves fold any gap between pos and feet back in as a nudge.
    std::vector<MapArena::MoverBody> bodies;
    bodies.push_back({&playerBody, true});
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

void Game::updatePlayer(float dt) {
    playerSystem.update(*this, dt);
}

void Game::updateProjectiles(float dt) {
    for (auto& proj : projectiles) {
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

        // Map walls stop projectiles (player and bot shots alike).
        if (mapArena) {
            int model = -1;
            float f = mapArena->collision().trace(it->prevPos, it->pos, &model);
            if (f < 1.0f && it->fromPlayer) mapArena->shootModel(model);  // shootable doors/buttons
            if (f < 1.0f) {
                Vec3 entry = it->prevPos + (it->pos - it->prevPos) * f;
                spawnExplosion(*this, entry, Vec3(1.0f, 0.5f, 0.2f), 12);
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
                    std::vector<int> more;
                    if (it->weapon == WeaponType::RAILGUN)
                        more = railSpecTargets((int)(&bot - bots.data()), it->pos, it->dir, it->life * it->speed);
                    if (bot.health <= 0) {
                        bool ambush = cloakTimer > 0.0f || ghostAmbushActive;
                        registerBotKill(*this, bot, it->weapon, ambush);
                    } else if (g_audio) {
                        g_audio->playHitAt(bot.pos.x, bot.pos.z, player.pos.x, player.pos.z);
                    }
                    hitRailSpecTargets(more, it->pos, it->damage);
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
        if (hit) {
            it = projectiles.erase(it);
        } else {
            ++it;
        }
    }
}


void Game::nextWave() {
    dailyDraws = 0;
    // The shop closes with the break. When the break timed out instead
    // of TAB, the (hidden) menu stayed up all wave: TAB skipped the live
    // wave, SPACE could not jump and Enter bought upgrades mid-fight.
    finishShopStats();
    showUpgradeMenu = false;
    waveSystem.nextWave(*this);
    beginWaveStats(false);

    // Detect wave fusion (same config the spawner used, editor overrides included)
    WaveConfig config = WaveEditor::configWithOverrides(wave);
    currentFusion = detectFusion(config.modifiers);
    fusionTime = 0.0f;
    missionDoneShown = false;
    RunResults::aimed(runTotals, waveShots0, waveHits0);
    if (!tutorialActive) offerMission(wave);
    const FusionEffect* fusion = getFusionEffect(currentFusion);
    if (currentFusion != WaveFusion::NONE) {
        printf("⚡ FUSION: %s — %s\n", fusion->name, fusion->description);
        fusionDisplayTimer = 3.0f;
        // Apply bot speed multiplier to the just-spawned wave
        float botSpeed = FusionBotSpeedScale(currentFusion);
        if (botSpeed != 1.0f) {
            for (auto& bot : bots) bot.moveSpeed *= botSpeed;
        }
        if (fusion->arenaShrinkRate > 0) {
            printf("⚠️ ARENA SHRINKING!\n");
        }
    } else {
        fusionDisplayTimer = 0.0f;  // no stale banner from a previous fusion wave
    }

    if (g_music) {
        g_music->playScene(wave % 5 == 0 ? MusicScene::BOSS : MusicScene::GAMEPLAY);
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

Vec3 Game::normalize(Vec3 v) {
    float len = v.length();
    return len > 0 ? Vec3(v.x / len, v.y / len, v.z / len) : Vec3();
}

float Game::distance(Vec3 a, Vec3 b) {
    return (a - b).length();
}

WaveStats::Weapon weaponStat(WeaponType w) {
    switch (w) {
    case WeaponType::LIGHTNING_GUN: return WaveStats::LIGHTNING;
    case WeaponType::PLASMA_RIFLE: return WaveStats::PLASMA;
    case WeaponType::GHOST_SNIPER: return WaveStats::SNIPER;
    default: return WaveStats::RAIL;
    }
}

void Game::beginWaveStats(bool resumed) {
    finishWaveStats("skipped");  // TAB skipped a wave that was still running
    waveStartHealth = player.health;  // after the wave-clear heal (game-over panel)
    waveStats.begin(wave, loadout == Loadout::GHOST ? "ghost" : "arena",
                    mapArena ? mapArena->name() : std::string(), resumed);
    waveStats.setDifficulty(difficultyKey(runDifficulty()));
    waveStats.setStakes(stakesWave);
    runTotals.onMap = mapArena ? 1 : 0;  // here: the map is gone when the run is left
    if (dailyKey) waveStats.setDaily(dailyRule().key);
}

void Game::openShopStats() {
    healReminded = false;
    if (!overclock) return;
    const auto& defs = overclock->getUpgrades();
    shopStats.open(wave, loadout == Loadout::GHOST ? "ghost" : "arena", upgradePoints,
                   ocOffers[0] >= 0 ? defs[ocOffers[0]].name : std::string(),
                   ocOffers[1] >= 0 ? defs[ocOffers[1]].name : std::string(),
                   SDL_GetTicks() / 1000.0);
}

void Game::finishShopStats() {
    std::string line = shopStats.close(upgradePoints, SDL_GetTicks() / 1000.0);
    if (line.empty()) return;
    printf("%s\n", line.c_str());
    const std::string statsPath = UserPaths::file("neon-wave-stats.log");
    if (!WaveStats::appendLine(statsPath, line))
        fprintf(stderr, "shop stats: cannot write %s\n", statsPath.c_str());
}

void Game::finishWaveStats(const char* result) {
    std::string line = waveStats.end(result);
    if (line.empty()) return;
    printf("%s\n", line.c_str());
    const std::string statsPath = UserPaths::file("neon-wave-stats.log");
    if (!WaveStats::appendLine(statsPath, line))
        fprintf(stderr, "wave stats: cannot write %s\n", statsPath.c_str());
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

float Game::botHitScale(const Entity& b) const {
    return (md3Bots && md3Bots->loaded()) ? botModelScale(b.botType) : 1.0f;
}

float Game::botHitHalfHeight(const Entity& b) const {
    return (md3Bots && md3Bots->loaded()) ? BOT_HIT_HALF_HEIGHT * botModelScale(b.botType) : 0.0f;
}

float Game::botHitRadiusFactor(const Entity& b) const {
    return (md3Bots && md3Bots->loaded()) ? BOT_HIT_RADIUS_SCALE * botModelScale(b.botType) : 1.0f;
}

void Game::findEligibleOverclocks(bool eligible[]) {
    const bool ghost = loadout == Loadout::GHOST;
    if (overclock) {
        const auto& defs = overclock->getUpgrades();
        for (int i = 0; i < OverclockRules::COUNT && i < (int)defs.size(); i++)
            eligible[i] = OverclockRules::availableFor(i, ghost) &&
                          !(railOnly() && (i == OverclockRules::PLASMA || i == OverclockRules::CHAIN)) &&
                          Unlocks::isUnlocked(i, achievementProgress) &&
                          overclock->getLevel(i) < defs[i].maxLevel;
    }
    ocEligible = 0;
    for (int i = 0; i < OverclockRules::COUNT; i++) ocEligible += eligible[i] ? 1 : 0;
}

void Game::stepDropChoice(int dir) {
    bool active[OverclockRules::COUNT] = {};
    for (int i = 0; i < OverclockRules::COUNT && overclock; i++) active[i] = overclock->getLevel(i) > 0;
    dropChoice = ShopRows::stepDrop(active, OverclockRules::COUNT, dropChoice, dir);
}

void Game::rollOverclockOffers() {
    bool eligible[OverclockRules::COUNT] = {};
    findEligibleOverclocks(eligible);
    Daily::Rng rnd = drawRng(100 + dailyDraws++);
    const int r1 = rnd(), r2 = rnd();
    OverclockRules::rollOffers(eligible, r1, r2, ocOffers);
    stepDropChoice(0);
    if ((upgradeSelection == 4 || upgradeSelection == 5) && ocOffers[upgradeSelection - 4] < 0)
        upgradeSelection = 0;
    if (overclock)
        printf("Shop: overclock offers %s / %s\n",
               ocOffers[0] >= 0 ? overclock->getUpgrades()[ocOffers[0]].name.c_str() : "-",
               ocOffers[1] >= 0 ? overclock->getUpgrades()[ocOffers[1]].name.c_str() : "-");
}

void Game::grantUpgrades(int level) {
    const int rows = 4;  // the shop's base upgrades (shop_rows.h)
    for (int i = 0; i < rows; i++)
        for (int l = 1; l < level && l < maxUpgradeLevel; l++) {
            upgradePoints++;
            const int before = upgradePoints;
            applyUpgrade(*this, i);
            if (upgradePoints == before) upgradePoints--;  // not sold (Ghost has no lightning gun)
        }
}

void Game::buyOverclocks(const char* idList) {
    if (!overclock || state != GameState::PLAYING) return;
    for (const char* p = idList; *p;) {
        char* end = nullptr;
        long id = strtol(p, &end, 10);
        if (end == p) { p++; continue; }
        p = end;
        if (id < 0 || id >= (long)overclock->getUpgrades().size()) continue;
        upgradePoints++;
        overclock->applyUpgrade(*this, (int)id);
        printf("Overclock: %s LV %d\n", overclock->getUpgrades()[id].name.c_str(),
               overclock->getLevel((int)id));
    }
}

void Game::saveAchievements() {
    AchievementSystem::saveFile(achievementProgress, UserPaths::file("achievements.dat").c_str());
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
