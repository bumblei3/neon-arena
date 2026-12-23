// input_system.cpp - Input handling implementation
// Extracted from Game::handleInput / handleKeyDown / handleKeyUp /
// handleMouseMotion / handleMouseButton / handlePlayingKeyDown /
// handleOptionsKeyDown in game.cpp. The input state (keys[], mouseX/Y,
// shootRequested, adsHeld, mouseSensitivity) stays on Game — updatePlayer()
// and hud.cpp read it directly.
#include "input/input_system.h"
#include "core/frame_pacing.h"
#include "core/game.h"
#include "input/gamepad.h"
#include "ui/hud.h"
#include "core/config.h"
#include "gameplay/specials.h"
#include "gameplay/weapons.h"
#include "core/savegame.h"
#include <cstdio>

// Cycle Arena weapons (mouse wheel / pad D-pad). Ghost has a single
// weapon, so cycling is a no-op there.
void InputSystem::cycleWeapon(Game& game, int dir) {
    if (game.loadout != Loadout::ARENA || game.showUpgradeMenu) return;
    const WeaponType order[3] = {WeaponType::RAILGUN, WeaponType::LIGHTNING_GUN,
                                 WeaponType::PLASMA_RIFLE};
    int idx = 0;
    for (int i = 0; i < 3; i++) {
        if (game.currentWeapon == order[i]) idx = i;
    }
    idx = (idx + dir + 3) % 3;
    game.currentWeapon = order[idx];
}

void InputSystem::pollEvents(Game& game) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) {
            if ((game.state == GameState::PLAYING || game.state == GameState::PAUSED) &&
                !game.tutorialActive) {  // a tutorial must not replace a real run's save
                game.recordDaily();  // a daily run ends here, it is not saved
                SavegameManager::save(game);
                game.finishShopStats();
            }
            game.running = false;
        } else if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
            // Resizable window: without this the scene/bloom buffers stay
            // 1280x720 while the window grows (image in one corner).
            if (game.renderer_ && event.window.data1 > 0 && event.window.data2 > 0)
                game.renderer_->resize(event.window.data1, event.window.data2);
        } else if (event.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN ||
                   event.type == SDL_EVENT_WINDOW_LEAVE_FULLSCREEN) {
            // keep the flag in sync when the compositor toggles it
            game.fullscreen = (event.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN);
        } else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
                   (event.key.key == SDLK_F11 ||
                    (event.key.key == SDLK_RETURN && (event.key.mod & SDL_KMOD_ALT)))) {
            // Fullscreen toggle in every state; Alt+Enter must not also
            // reach the menus (Enter selects / buys).
            game.setFullscreen(!game.fullscreen);
        } else if (game.splashT > 0.0f && game.state == GameState::MENU &&
                   ((event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) ||
                    event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN)) {
            // The title card (ui/splash.h): any key, click or pad button
            // skips it, and only that: Enter must not also pick an item.
            game.splashT = 0.0f;
            game.padHints = event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        } else if (event.type == SDL_EVENT_KEY_DOWN) {
            game.padHints = false;
            handleKeyDown(game, event);
        } else if (event.type == SDL_EVENT_KEY_UP) {
            handleKeyUp(game, event);
        } else if (event.type == SDL_EVENT_MOUSE_MOTION) {
            handleMouseMotion(game, event);
        } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP) {
            game.padHints = false;
            handleMouseButton(game, event);
        } else if (event.type == SDL_EVENT_MOUSE_WHEEL) {
            if (game.state == GameState::PLAYING && event.wheel.y != 0)
                cycleWeapon(game, event.wheel.y > 0 ? -1 : 1);
        } else if (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
            handlePadAxis(game, event);  // menus only: PlayerSystem reads the sticks in play
        } else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
            game.padHints = true;
            if (padCapture(game, event.gbutton.button)) continue;
            if (padMenuPress(game, event.gbutton.button, false)) {
                game.padNav.press(event.gbutton.button, SDL_GetTicks());
                continue;
            }
            // Wave-clear shop: d-pad picks a row, A buys, START goes on
            // (the pad could only skip the shop before).
            if (game.showUpgradeMenu && game.state == GameState::PLAYING) {
                const auto b = event.gbutton.button;
                if (b == SDL_GAMEPAD_BUTTON_DPAD_UP) moveUpgradeSelection(game, -1);
                else if (b == SDL_GAMEPAD_BUTTON_DPAD_DOWN) moveUpgradeSelection(game, 1);
                else if (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT) stepUpgradeChoice(game, -1);
                else if (b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) stepUpgradeChoice(game, 1);
                else if (b == SDL_GAMEPAD_BUTTON_SOUTH) applyUpgrade(game, game.upgradeSelection);
                else if (b == SDL_GAMEPAD_BUTTON_START) {
                    game.leaveShop();
                }
                continue;  // no shot, jump or weapon change in the shop
            }
            // START = next wave (the pad had no way to skip the break)
            // or, in a fight, pause.
            if (event.gbutton.button == SDL_GAMEPAD_BUTTON_START && game.state == GameState::PLAYING) {
                if (game.waveComplete) {
                    game.showUpgradeMenu = false;
                    game.nextWave();
                } else {
                    sendKey(game, SDLK_ESCAPE, false);
                }
            }
            padFight(game, event.gbutton.button, true);
        } else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
            game.padNav.release(event.gbutton.button);
            padFight(game, event.gbutton.button, false);
        } else if (event.type == SDL_EVENT_GAMEPAD_ADDED || event.type == SDL_EVENT_GAMEPAD_REMOVED) {
            GamepadInput::handleDeviceEvent(event);
            if (!GamepadInput::get().connected) {
                game.padHints = false;
                game.padNav = PadMenu::Nav();
                letGoOfPad(game);
                game.shootRequested = false;
            }
        }
    }
    const int again = game.padNav.due(SDL_GetTicks());
    if (again >= 0) padMenuPress(game, again, true);
}

PadMenu::Screen InputSystem::padScreen(const Game& game) const {
    using S = PadMenu::Screen;
    switch (game.state) {
    case GameState::PLAYING:
        return game.tutorialActive && game.tutorial.done() ? S::TUTORIAL_DONE : S::PLAYING;
    case GameState::PAUSED: return S::PAUSED;
    case GameState::GAME_OVER: return S::GAME_OVER;
    case GameState::MAP_SELECT:
    case GameState::ACHIEVEMENTS: return S::LIST;
    case GameState::OPTIONS:
        if (!game.bindingPage) return S::MENU;
        return game.bindingCapture >= 0 ? S::CAPTURE : S::BINDINGS;
    default: return S::MENU;
    }
}

// Straight to the handler, not through keys[]: a pad button is no held key.
void InputSystem::sendKey(Game& game, SDL_Keycode key, bool repeat) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.down = true;
    e.key.repeat = repeat;
    e.key.key = key;  // scancode stays UNKNOWN: matches no binding
    handleKeyDown(game, e);
    game.keys[SDL_SCANCODE_UNKNOWN] = false;
}

bool InputSystem::padMenuPress(Game& game, int button, bool repeat) {
    const PadMenu::Screen screen = padScreen(game);
    const SDL_Keycode key = PadMenu::keyFor(screen, button, PadCombat::leavesWithY(game.padBinds));
    if (key != SDLK_UNKNOWN) sendKey(game, key, repeat);
    // In play an unused button goes on to the game actions.
    return key != SDLK_UNKNOWN || screen != PadMenu::Screen::PLAYING;
}

// The gamepad's bindings page waits for a button: this one, or START and
// BACK to leave things as they are. B can be bound, so it does not cancel.
bool InputSystem::padCapture(Game& game, int button) {
    if (game.state != GameState::OPTIONS || !game.bindingPage || !game.bindingPad || game.bindingCapture < 0)
        return false;
    letGoOfPad(game);
    if (game.padBinds.set(game.bindingCapture, button)) game.saveOptions();
    game.bindingCapture = -1;
    return true;
}

void InputSystem::letGoOfPad(Game& game) {
    if (game.padHeld.alt) altFire(game, false);
    if (game.padHeld.jump) game.keys[SDL_SCANCODE_SPACE] = false;
    if (game.padHeld.fire()) game.shootRequested = false;
    const bool l = game.padHeld.trigL, r = game.padHeld.trigR;
    game.padHeld = PadCombat::Held();
    if (GamepadInput::get().connected) { game.padHeld.trigL = l; game.padHeld.trigR = r; }
}

// Pressed only in a fight, let go anywhere.
void InputSystem::padFight(Game& game, int button, bool down) {
    using A = PadCombat::Action;
    const A action = PadCombat::actionFor(game.padBinds, button, game.loadout == Loadout::GHOST);
    if (!down) {
        if (action == A::FIRE && game.padHeld.fire()) {
            game.padHeld.fireButton(game.padBinds.slotOf(button), false);
            game.shootRequested = game.padHeld.fire();
        } else if (action == A::ALT && game.padHeld.alt) {
            game.padHeld.alt = false;
            altFire(game, false);
        } else if (action == A::JUMP && game.padHeld.jump) {
            game.padHeld.jump = false;
            game.keys[SDL_SCANCODE_SPACE] = false;
        }
        return;
    }
    if (game.state != GameState::PLAYING || game.showUpgradeMenu) return;
    switch (action) {
    case A::FIRE:
        game.padHeld.fireButton(game.padBinds.slotOf(button), true);
        game.shootRequested = true;
        GamepadInput::rumble(0.25f, 80);
        break;
    case A::ALT: game.padHeld.alt = true; altFire(game, true); break;
    case A::JUMP: game.padHeld.jump = game.keys[SDL_SCANCODE_SPACE] = true; break;
    case A::WEAPON_PREV: cycleWeapon(game, -1); break;
    case A::WEAPON_NEXT: cycleWeapon(game, 1); break;
    case A::SPRINT: game.padHeld.sprint = true; game.padHeld.crouch = false; break;
    case A::CROUCH: game.padHeld.crouch = !game.padHeld.crouch; game.padHeld.sprint = false; break;
    case A::BLAST: activateNuclearBlast(game); break;
    case A::SLOW: activateTimeSlow(game); break;
    case A::SHIELD: activateShield(game); break;
    case A::SCAN: activateScannerSweep(game); break;
    case A::EMP: activateEMPBlast(game); break;
    case A::NUKE: activateTacNuke(game); break;
    case A::CLOAK: activateCloak(game); break;
    case A::NONE: break;
    }
}

void InputSystem::handlePadAxis(Game& game, SDL_Event& event) {
    const float v = event.gaxis.value / 32767.0f;
    if (v > PadMenu::ON || v < -PadMenu::ON) game.padHints = true;
    // Triggers: buttons for the game. In a menu they stay "up" unless a
    // binding waits for one, so one held through the shop fires after it.
    const bool left = event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER;
    if (left || event.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
        bool& was = left ? game.padHeld.trigL : game.padHeld.trigR;
        const int button = left ? PadCombat::TRIGGER_L : PadCombat::TRIGGER_R;
        const bool down = PadCombat::triggerDown(v, was);
        if (down == was) return;
        if (!down) {
            was = false;
            padFight(game, button, false);
        } else if (game.state == GameState::PLAYING && !game.showUpgradeMenu) {
            was = true;
            padFight(game, button, true);
        } else if (game.state == GameState::OPTIONS) {
            was = true;
            padCapture(game, button);
        }
        return;
    }
    PadMenu::Nav& nav = game.padNav;
    if (event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX) nav.x = v;
    else if (event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY) nav.y = v;
    else return;
    const int dir = PadMenu::stickButton(nav.x, nav.y, nav.stick);
    if (dir == nav.stick) return;
    if (nav.stick >= 0) nav.release(nav.stick);
    nav.stick = dir;
    if (dir >= 0 && game.state != GameState::PLAYING) {
        padMenuPress(game, dir, false);
        nav.press(dir, SDL_GetTicks());
    }
}

void InputSystem::handleKeyDown(Game& game, SDL_Event& event) {
    game.keys[event.key.scancode] = true;
    // Map page: held UP/DOWN scrolls (key repeat) through ~90 maps.
    if (game.state == GameState::MAP_SELECT) {
        game.handleMapSelectKey(event);
        return;
    }
    if (event.key.repeat) return;

    if (game.state == GameState::MENU) {
        game.handleMenuInput(event);
    } else if (game.state == GameState::PAUSED) {
        if (event.key.key == SDLK_ESCAPE) {
            game.state = GameState::PLAYING;
            SDL_SetWindowRelativeMouseMode(game.window_, true);
        } else if (event.key.key == SDLK_Q) {
            game.recordDaily();
            game.finishShopStats();  // the player may quit from the menu
            game.state = GameState::MENU;
            SDL_SetWindowRelativeMouseMode(game.window_, false);
            game.updateMenuItems();
        }
    } else if (game.state == GameState::PLAYING) {
        handlePlayingKeyDown(game, event);
    } else if (game.state == GameState::OPTIONS) {
        handleOptionsKeyDown(game, event);
    } else if (game.state == GameState::ACHIEVEMENTS) {
        const int rows = (int)AchievementSystem::ID::COUNT;
        const SDL_Keycode k = event.key.key;
        if (k == SDLK_UP || k == SDLK_W) game.achSelection = (game.achSelection + rows - 1) % rows;
        else if (k == SDLK_DOWN || k == SDLK_S) game.achSelection = (game.achSelection + 1) % rows;
        else if (k == SDLK_PAGEUP) game.achSelection = std::max(0, game.achSelection - 6);
        else if (k == SDLK_PAGEDOWN) game.achSelection = std::min(rows - 1, game.achSelection + 6);
        else if (k == SDLK_ESCAPE || k == SDLK_RETURN || k == SDLK_SPACE) {
            game.state = GameState::MENU;
            game.updateMenuItems();
        }
    } else if (game.state == GameState::DAILY) {
        if (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE) {
            game.startDaily(game.dailyPageKey);
        } else if (event.key.key == SDLK_ESCAPE) {
            game.state = GameState::MENU;
            game.updateMenuItems();
        }
    } else if (game.state == GameState::HELP) {
        if (event.key.key == SDLK_ESCAPE || event.key.key == SDLK_RETURN ||
            event.key.key == SDLK_SPACE) {
            game.state = GameState::MENU;
            game.updateMenuItems();
        }
    } else if (game.state == GameState::GAME_OVER) {
        if (event.key.key == SDLK_SPACE) {
            if (game.dailyKey) game.startDaily(game.dailyKey);
            else game.startNewRun(game.loadout);
        } else if (event.key.key == SDLK_ESCAPE) {
            game.state = GameState::MENU;
            SDL_SetWindowRelativeMouseMode(game.window_, false);
            game.updateMenuItems();
        }
    }
}

void InputSystem::handleKeyUp(Game& game, SDL_Event& event) {
    game.keys[event.key.scancode] = false;
}

void InputSystem::handleMouseMotion(Game& game, SDL_Event& event) {
    if (game.state != GameState::PLAYING) return;
    // Accumulate: a 500-1000 Hz mouse sends several motion events per
    // frame; assigning kept only the last one and dropped the rest.
    // PlayerSystem::update consumes and clears the sum once per frame.
    game.mouseX += event.motion.xrel;
    game.mouseY += event.motion.yrel;
}

void InputSystem::handleMouseButton(Game& game, SDL_Event& event) {
    if (game.state != GameState::PLAYING) return;

    if (event.button.button == SDL_BUTTON_LEFT) {
        game.shootRequested = (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
    }
    if (event.button.button == SDL_BUTTON_RIGHT)
        altFire(game, event.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
}

void InputSystem::altFire(Game& game, bool down) {
    if (down) {
        // Ghost: the scope. Arena: the lightning beam, and the scope while
        // the railgun is in hand.
        if (game.loadout == Loadout::GHOST || game.currentWeapon == WeaponType::RAILGUN) {
            if (game.adsToggle) game.adsHeld = !game.adsHeld;
            else game.adsHeld = true;
        }
        if (game.loadout != Loadout::GHOST) game.shootLightning = true;
    } else {
        game.shootLightning = false;
        if (!game.adsToggle) game.adsHeld = false;
    }
}

void InputSystem::handlePlayingKeyDown(Game& game, SDL_Event& event) {
    if (game.tutorialActive && game.tutorial.done()) {
        if (event.key.key == SDLK_RETURN) {  // straight into a real Arena run
            game.tutorialActive = false;
            if (game.applyMapChoice()) game.startNewRun(Loadout::ARENA);
            else { game.state = GameState::MENU; game.updateMenuItems(); }
            return;
        }
        if (event.key.key == SDLK_ESCAPE) {
            game.resetGame();  // clears the tutorial
            game.state = GameState::MENU;
            SDL_SetWindowRelativeMouseMode(game.window_, false);
            game.updateMenuItems();
            return;
        }
    }
    if (event.key.key == SDLK_ESCAPE) {
        game.state = GameState::PAUSED;
        SDL_SetWindowRelativeMouseMode(game.window_, false);
        if (!game.tutorialActive) SavegameManager::save(game);
    }
    if (event.key.key == SDLK_F1) {
        game.showPerfOverlay = !game.showPerfOverlay;
    }
    if (game.showUpgradeMenu) {
        handleUpgradeInput(game, event);
    } else if (event.key.key == SDLK_TAB && game.waveComplete) {
        // TAB, not SPACE: SPACE is jump (see handleUpgradeInput)
        game.nextWave();
    }

    // Weapon switching (rebindable; Q/4 remain fixed alternates)
    SDL_Scancode sc = event.key.scancode;
    if (game.loadout == Loadout::GHOST) {
        if (sc == game.binds[Game::BIND_WEAPON_1] || event.key.key == SDLK_4) {
            game.currentWeapon = WeaponType::GHOST_SNIPER;
        }
        if (sc == game.binds[Game::BIND_SCAN]) activateScannerSweep(game);
        if (sc == game.binds[Game::BIND_EMP]) activateEMPBlast(game);
        if (sc == game.binds[Game::BIND_NUKE] || event.key.key == SDLK_N) activateTacNuke(game);
        if (sc == game.binds[Game::BIND_CLOAK]) activateCloak(game);
    } else {
        if (sc == game.binds[Game::BIND_WEAPON_1]) game.currentWeapon = WeaponType::RAILGUN;
        if (sc == game.binds[Game::BIND_WEAPON_2]) game.currentWeapon = WeaponType::LIGHTNING_GUN;
        if (sc == game.binds[Game::BIND_WEAPON_3]) game.currentWeapon = WeaponType::PLASMA_RIFLE;
        if (event.key.key == SDLK_Q) game.currentWeapon = WeaponType::LIGHTNING_GUN;
        if (sc == game.binds[Game::BIND_BLAST]) activateNuclearBlast(game);
        if (sc == game.binds[Game::BIND_SLOW]) activateTimeSlow(game);
        if (sc == game.binds[Game::BIND_SHIELD]) activateShield(game);
    }
}

void InputSystem::handleOptionsKeyDown(Game& game, SDL_Event& event) {
    // Key-bindings sub-page intercepts all keys while active.
    if (game.bindingPage) {
        if (game.bindingCapture >= 0 && game.bindingPad) {
            if (event.key.key == SDLK_ESCAPE) game.bindingCapture = -1;  // it waits for the pad
            return;
        }
        if (game.bindingCapture >= 0) {
            if (event.key.key != SDLK_ESCAPE) {
                SDL_Scancode sc = event.key.scancode;
                int cap = game.bindingCapture;
                for (int i = 0; i < Game::BIND_COUNT; i++) {
                    if (game.binds[i] == sc) game.binds[i] = game.binds[cap]; // swap on conflict
                }
                game.binds[cap] = sc;
                game.saveOptions();
            }
            game.bindingCapture = -1;
            return;
        }
        if (event.key.key == SDLK_ESCAPE) {
            game.bindingPage = false;
            game.menuSelection = Game::OPT_BINDINGS;
            return;
        }
        if (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE) {
            game.bindingCapture = game.bindingSelection;
            return;
        }
        if (event.key.key == SDLK_0) {
            if (game.bindingPad) {
                letGoOfPad(game);
                game.padBinds = PadCombat::Binds();
            } else {
                game.resetBinds();
            }
            game.saveOptions();
            return;
        }
        if (event.key.key == SDLK_UP)
            game.bindingSelection = (game.bindingSelection + game.bindingRows() - 1) % game.bindingRows();
        if (event.key.key == SDLK_DOWN)
            game.bindingSelection = (game.bindingSelection + 1) % game.bindingRows();
        if (event.key.key == SDLK_LEFT || event.key.key == SDLK_RIGHT) {
            game.bindingPad = !game.bindingPad;
            game.bindingSelection = 0;
        }
        return;
    }
    if (event.key.key == SDLK_ESCAPE) {
        game.state = GameState::MENU;
    }
    // Enter the key-bindings sub-page from its options row
    // Enter on BACK leaves like ESC (it did nothing).
    if (game.menuSelection == Game::OPT_BACK &&
        (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE)) {
        game.state = GameState::MENU;
        return;
    }
    if (game.menuSelection == Game::OPT_BINDINGS &&
        (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE || event.key.key == SDLK_RIGHT)) {
        game.bindingPage = true;
        game.bindingPad = game.padHints;  // the list of the device in hand first
        game.bindingSelection = 0;
        game.bindingCapture = -1;
        return;
    }
    if (event.key.key == SDLK_LEFT && game.menuSelection == 0) {
        game.mouseSensitivity -= MOUSE_SENSITIVITY_STEP;
        if (game.mouseSensitivity < MIN_MOUSE_SENSITIVITY) game.mouseSensitivity = MIN_MOUSE_SENSITIVITY;
        game.saveOptions();
    }
    if (event.key.key == SDLK_RIGHT && game.menuSelection == 0) {
        game.mouseSensitivity += MOUSE_SENSITIVITY_STEP;
        if (game.mouseSensitivity > MAX_MOUSE_SENSITIVITY) game.mouseSensitivity = MAX_MOUSE_SENSITIVITY;
        game.saveOptions();
    }
    if (event.key.key == SDLK_LEFT && game.menuSelection == 1) {
        game.bloomIntensity -= 0.2f;
        if (game.bloomIntensity < 0.0f) game.bloomIntensity = 0.0f;
        game.saveOptions();
    }
    if (event.key.key == SDLK_RIGHT && game.menuSelection == 1) {
        game.bloomIntensity += 0.2f;
        if (game.bloomIntensity > 2.0f) game.bloomIntensity = 2.0f;
        game.saveOptions();
    }
    if (event.key.key == SDLK_LEFT && game.menuSelection == 2) {
        game.sfxVolume -= 0.1f;
        if (game.sfxVolume < 0.0f) game.sfxVolume = 0.0f;
        game.applyAudioOptions();
        game.saveOptions();
    }
    if (event.key.key == SDLK_RIGHT && game.menuSelection == 2) {
        game.sfxVolume += 0.1f;
        if (game.sfxVolume > 1.0f) game.sfxVolume = 1.0f;
        game.applyAudioOptions();
        game.saveOptions();
    }
    if (event.key.key == SDLK_LEFT && game.menuSelection == 3) {
        game.musicVolume -= 0.1f;
        if (game.musicVolume < 0.0f) game.musicVolume = 0.0f;
        game.applyAudioOptions();
        game.saveOptions();
    }
    if (event.key.key == SDLK_RIGHT && game.menuSelection == 3) {
        game.musicVolume += 0.1f;
        if (game.musicVolume > 1.0f) game.musicVolume = 1.0f;
        game.applyAudioOptions();
        game.saveOptions();
    }
    if (event.key.key == SDLK_LEFT && game.menuSelection == 4) {
        game.fovScale -= 0.1f;
        if (game.fovScale < 0.8f) game.fovScale = 0.8f;
        game.saveOptions();
    }
    if (event.key.key == SDLK_RIGHT && game.menuSelection == 4) {
        game.fovScale += 0.1f;
        if (game.fovScale > 1.5f) game.fovScale = 1.5f;
        game.saveOptions();
    }
    if ((event.key.key == SDLK_LEFT || event.key.key == SDLK_RIGHT) && game.menuSelection == 5) {
        game.invertY = !game.invertY;
        game.saveOptions();
    }
    if ((event.key.key == SDLK_LEFT || event.key.key == SDLK_RIGHT) && game.menuSelection == 6) {
        game.adsToggle = !game.adsToggle;
        game.saveOptions();
    }
    if (event.key.key == SDLK_LEFT && game.menuSelection == 7) {
        game.padDeadzone -= 1000;
        if (game.padDeadzone < 0) game.padDeadzone = 0;
        GamepadInput::get().deadzone = game.padDeadzone;
        game.saveOptions();
    }
    if (event.key.key == SDLK_RIGHT && game.menuSelection == 7) {
        game.padDeadzone += 1000;
        if (game.padDeadzone > 16000) game.padDeadzone = 16000;
        GamepadInput::get().deadzone = game.padDeadzone;
        game.saveOptions();
    }
    if (event.key.key == SDLK_LEFT && game.menuSelection == 8) {
        game.padLookScale -= 0.1f;
        if (game.padLookScale < 0.3f) game.padLookScale = 0.3f;
        game.saveOptions();
    }
    if (event.key.key == SDLK_RIGHT && game.menuSelection == 8) {
        game.padLookScale += 0.1f;
        if (game.padLookScale > 3.0f) game.padLookScale = 3.0f;
        game.saveOptions();
    }
    if ((event.key.key == SDLK_LEFT || event.key.key == SDLK_RIGHT) && game.menuSelection == 9) {
        game.german = !game.german;
        game.saveOptions();
        game.updateMenuItems();
    }
    // Fullscreen row: LEFT/RIGHT/ENTER toggle (setFullscreen persists it)
    if (game.menuSelection == Game::OPT_FULLSCREEN &&
        (event.key.key == SDLK_LEFT || event.key.key == SDLK_RIGHT ||
         event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE)) {
        game.setFullscreen(!game.fullscreen);
    }
    // FPS cap row: LEFT/RIGHT step AUTO / 60 / 120 / 144 / 240
    if (game.menuSelection == Game::OPT_FPS_CAP &&
        (event.key.key == SDLK_LEFT || event.key.key == SDLK_RIGHT)) {
        game.fpsCap = stepFpsCap(game.fpsCap, event.key.key == SDLK_RIGHT ? +1 : -1);
        game.saveOptions();
    }
    // Effects row: LEFT/RIGHT/ENTER toggle
    if (game.menuSelection == Game::OPT_EFFECTS &&
        (event.key.key == SDLK_LEFT || event.key.key == SDLK_RIGHT ||
         event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE)) {
        game.reducedEffects = !game.reducedEffects;
        game.saveOptions();
    }
    const bool change = event.key.key == SDLK_LEFT || event.key.key == SDLK_RIGHT ||
                        event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE;
    if (game.menuSelection == Game::OPT_COLOR_AID && change) {
        game.colorAid = ColorAid::step(game.colorAid, event.key.key == SDLK_LEFT ? -1 : +1);
        game.saveOptions();
    }
    if (game.menuSelection == Game::OPT_HUD_SIZE && change) {
        game.largeHud = !game.largeHud;
        game.saveOptions();
    }
    // Difficulty row: LEFT/RIGHT step EASY / NORMAL / HARD (next wave on)
    if (game.menuSelection == Game::OPT_DIFFICULTY &&
        (event.key.key == SDLK_LEFT || event.key.key == SDLK_RIGHT)) {
        game.difficulty = (int)stepDifficulty(difficultyFromInt(game.difficulty),
                                              event.key.key == SDLK_RIGHT ? +1 : -1);
        game.saveOptions();
    }
    if (event.key.key == SDLK_UP) {
        game.menuSelection--;
        if (game.menuSelection < 0) game.menuSelection = Game::OPT_ROWS - 1;
    }
    if (event.key.key == SDLK_DOWN) {
        game.menuSelection++;
        if (game.menuSelection >= Game::OPT_ROWS) game.menuSelection = 0;
    }
}
