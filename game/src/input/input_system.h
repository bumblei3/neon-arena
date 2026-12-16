// input_system.h - Input handling (extracted from game.cpp)
#pragma once
#include <SDL3/SDL.h>

#include "input/pad_menu.h"

class Game;

// InputSystem owns the input *logic* (event dispatch + key/mouse/gamepad
// handlers). The input *state* (keys[], mouseX/Y, shootRequested, adsHeld,
// mouseSensitivity) stays on Game — updatePlayer() and hud.cpp read those
// fields directly, so moving the state would force changes across files.
// WaveSystem used the same split.
class InputSystem {
public:
    void pollEvents(Game& game);
    void handleKeyDown(Game& game, SDL_Event& event);
    void handleKeyUp(Game& game, SDL_Event& event);
    void handleMouseMotion(Game& game, SDL_Event& event);
    void handleMouseButton(Game& game, SDL_Event& event);
    void handlePlayingKeyDown(Game& game, SDL_Event& event);
    void handleOptionsKeyDown(Game& game, SDL_Event& event);
private:
    void cycleWeapon(Game& game, int dir);
    PadMenu::Screen padScreen(const Game& game) const;
    void sendKey(Game& game, SDL_Keycode key, bool repeat);
    // The button as the key it stands for on this page (pad_menu.h).
    // false: the game is being played and the button is a game action.
    bool padMenuPress(Game& game, int button, bool repeat);
    void padFight(Game& game, int button, bool down);  // a game action's button
    bool padCapture(Game& game, int button);  // true: it was bound or refused
    void letGoOfPad(Game& game);              // as if every button had been released
    void altFire(Game& game, bool down);    // right mouse button, the pad's ALT
    void handlePadAxis(Game& game, SDL_Event& event);
};
