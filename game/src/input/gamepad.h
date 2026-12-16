// gamepad.h - the first connected gamepad for single-player input: stick
// and trigger state with deadzone, hot-plug events. (Was part of
// CoopManager, which also held a shared-screen coop mode that nothing
// could turn on; coop was removed in the 2026-12-11 feature audit.)
#pragma once
#include <SDL3/SDL.h>

class GamepadInput {
public:
    struct State {
        float leftStickX = 0, leftStickY = 0;    // Movement
        float rightStickX = 0, rightStickY = 0;  // Aiming
        float rightTrigger = 0;                  // Fire
        float leftTrigger = 0;                   // Alt fire
        bool connected = false;
        int deadzone = 8000;
    };

    static void init();
    static void shutdown();
    static void update();
    static void handleDeviceEvent(const SDL_Event& event);
    static State& get() { return state; }
    static void rumble(float strength, int ms);  // nothing without a pad

private:
    static State state;
    static SDL_Gamepad* controller;
};
