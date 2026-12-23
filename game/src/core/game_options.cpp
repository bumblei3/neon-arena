// game_options.cpp - options.cfg, key bindings, volume and fullscreen
#include "core/game.h"
#include "core/frame_pacing.h"
#include "input/gamepad.h"
#include <cstring>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <algorithm>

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
            } else if (strcmp(key, "stealth_hints_arena") == 0) {
                stealthHintsShown[0] = (int)value;
            } else if (strcmp(key, "stealth_hints_ghost") == 0) {
                stealthHintsShown[1] = (int)value;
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
                for (int i = 0; i < PadCombat::SLOT_COUNT; i++)
                    if (strcmp(key, PadCombat::slotKey(i)) == 0) padBinds.b[i] = (int)value;
            }
        }
        fclose(f);
    }
    padBinds.sanitize();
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
    for (int i = 0; i < PadCombat::SLOT_COUNT; i++)
        fprintf(f, "%s %d\n", PadCombat::slotKey(i), padBinds.b[i]);
    fprintf(f, "fov_scale %.2f\n", fovScale);
    fprintf(f, "fullscreen %.0f\n", fullscreen ? 1.0f : 0.0f);
    fprintf(f, "fps_cap %d\n", fpsCap);
    fprintf(f, "difficulty %d\n", difficulty);
    fprintf(f, "stealth_hints_arena %d\n", stealthHintsShown[0]);
    fprintf(f, "stealth_hints_ghost %d\n", stealthHintsShown[1]);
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
