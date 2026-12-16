// pad_menu.h - the gamepad in menus: which key a button stands for (pure)
//
// The pages handle keys; a pad button is passed on as the key it stands
// for, so there is one set of rules per page. A selects, B goes back, as
// on every pad. Not on the game-over panel: A fires and B jumps, and
// whoever dies shooting would start the next run before seeing the score.
// START and Y there, and Y leaves a paused run too. Where Y was bound to
// firing or jumping only BACK leaves (`yLeaves`, pad_combat.h).
#pragma once
#include <SDL3/SDL.h>

namespace PadMenu {

enum class Screen {
    MENU,       // main menu, options, help, daily page
    LIST,       // long lists: maps, achievements
    BINDINGS,   // key bindings: Y resets the page
    CAPTURE,    // waiting for a key to bind: only "cancel" makes sense
    PAUSED,
    GAME_OVER,
    TUTORIAL_DONE,
    PLAYING     // only pausing; the rest are game actions
};

// The key for a button on that screen, SDLK_UNKNOWN for none.
inline SDL_Keycode keyFor(Screen s, int button, bool yLeaves = true) {
    if (s == Screen::CAPTURE) return button == SDL_GAMEPAD_BUTTON_EAST ? SDLK_ESCAPE : SDLK_UNKNOWN;
    if (s == Screen::PLAYING) return button == SDL_GAMEPAD_BUTTON_BACK ? SDLK_ESCAPE : SDLK_UNKNOWN;
    if (s == Screen::PAUSED) {
        switch (button) {
        case SDL_GAMEPAD_BUTTON_SOUTH: case SDL_GAMEPAD_BUTTON_EAST:
        case SDL_GAMEPAD_BUTTON_START: case SDL_GAMEPAD_BUTTON_BACK: return SDLK_ESCAPE;  // go on
        case SDL_GAMEPAD_BUTTON_NORTH: return SDLK_Q;  // main menu
        default: return SDLK_UNKNOWN;
        }
    }
    if (s == Screen::GAME_OVER || s == Screen::TUTORIAL_DONE) {
        if (button == SDL_GAMEPAD_BUTTON_START) return s == Screen::GAME_OVER ? SDLK_SPACE : SDLK_RETURN;
        if (button == SDL_GAMEPAD_BUTTON_BACK) return SDLK_ESCAPE;
        return button == SDL_GAMEPAD_BUTTON_NORTH && yLeaves ? SDLK_ESCAPE : SDLK_UNKNOWN;
    }
    if (s == Screen::BINDINGS && button == SDL_GAMEPAD_BUTTON_NORTH) return SDLK_0;
    switch (button) {
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return SDLK_UP;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return SDLK_DOWN;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return SDLK_LEFT;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return SDLK_RIGHT;
    case SDL_GAMEPAD_BUTTON_SOUTH: case SDL_GAMEPAD_BUTTON_START: return SDLK_RETURN;
    case SDL_GAMEPAD_BUTTON_EAST: case SDL_GAMEPAD_BUTTON_BACK: return SDLK_ESCAPE;
    default: break;
    }
    if (s == Screen::LIST) {
        if (button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) return SDLK_PAGEUP;
        if (button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) return SDLK_PAGEDOWN;
        if (button == SDL_GAMEPAD_BUTTON_WEST) return SDLK_N;  // map page: neon look
    }
    return SDLK_UNKNOWN;
}

// The left stick as a d-pad: which direction button it stands for, -1 for
// none. Pushed past ON it counts, and until it is back under OFF, so a
// stick resting near the edge does not flicker. Axis values -1..1.
constexpr float ON = 0.6f, OFF = 0.4f;
inline int stickButton(float x, float y, int held) {
    const float ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
    if (held == SDL_GAMEPAD_BUTTON_DPAD_UP && y < -OFF) return held;
    if (held == SDL_GAMEPAD_BUTTON_DPAD_DOWN && y > OFF) return held;
    if (held == SDL_GAMEPAD_BUTTON_DPAD_LEFT && x < -OFF) return held;
    if (held == SDL_GAMEPAD_BUTTON_DPAD_RIGHT && x > OFF) return held;
    if (ax < ON && ay < ON) return -1;
    if (ay >= ax) return y < 0 ? SDL_GAMEPAD_BUTTON_DPAD_UP : SDL_GAMEPAD_BUTTON_DPAD_DOWN;
    return x < 0 ? SDL_GAMEPAD_BUTTON_DPAD_LEFT : SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
}

// A held direction or shoulder button repeats, as a held key does.
struct Nav {
    static constexpr uint64_t DELAY = 400, EVERY = 70;  // ms
    int held = -1;        // button that repeats
    int stick = -1;       // direction the stick stands for
    float x = 0, y = 0;   // left stick
    uint64_t next = 0;

    static bool repeats(int b) {
        return b == SDL_GAMEPAD_BUTTON_DPAD_UP || b == SDL_GAMEPAD_BUTTON_DPAD_DOWN ||
               b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER;
    }
    void press(int b, uint64_t now) { held = repeats(b) ? b : -1; next = now + DELAY; }
    void release(int b) { if (held == b) held = -1; }
    // The button due again at `now`, -1 for none.
    int due(uint64_t now) {
        if (held < 0 || now < next) return -1;
        next = now + EVERY;
        return held;
    }
};

}  // namespace PadMenu
