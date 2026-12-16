#include "input/gamepad.h"
#include <cstdio>

GamepadInput::State GamepadInput::state;
SDL_Gamepad* GamepadInput::controller = nullptr;

void GamepadInput::init() {
    // Initialize SDL Gamepad subsystem
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        printf("Warning: Failed to init Gamepad: %s\n", SDL_GetError());
        return;
    }

    // Check for connected gamepads (SDL3 opens by joystick ID, not index)
    int numGamepads = 0;
    SDL_JoystickID* gamepads = SDL_GetGamepads(&numGamepads);
    printf("Found %d gamepad(s)\n", numGamepads);

    if (gamepads && numGamepads > 0) {
        controller = SDL_OpenGamepad(gamepads[0]);
        if (controller) {
            printf("Controller connected: %s\n", SDL_GetGamepadName(controller));
            state.connected = true;
        } else {
            printf("Failed to open controller: %s\n", SDL_GetError());
        }
    }
    SDL_free(gamepads);
    
    printf("Gamepad: controller %s\n", state.connected ? "connected" : "not found");
}

void GamepadInput::shutdown() {
    if (controller) {
        SDL_CloseGamepad(controller);
        controller = nullptr;
    }
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
}

void GamepadInput::handleDeviceEvent(const SDL_Event& event) {
    if (event.type == SDL_EVENT_GAMEPAD_ADDED) {
        if (!controller && SDL_IsGamepad(event.gdevice.which)) {
            controller = SDL_OpenGamepad(event.gdevice.which);
            state.connected = controller != nullptr;
            if (controller) {
                printf("Controller connected: %s\n", SDL_GetGamepadName(controller));
            }
        }
    } else if (event.type == SDL_EVENT_GAMEPAD_REMOVED) {
        if (controller && SDL_GetJoystickID(SDL_GetGamepadJoystick(controller)) == event.gdevice.which) {
            SDL_CloseGamepad(controller);
            controller = nullptr;
            const int deadzone = state.deadzone;
            state = State();  // sticks at rest: a held one ran on
            state.deadzone = deadzone;
        }
    }
}

void GamepadInput::rumble(float strength, int ms) {
    if (!controller) return;
    const Uint16 v = (Uint16)(strength * 65535.0f);
    SDL_RumbleGamepad(controller, v, v, (Uint32)ms);
}

void GamepadInput::update() {
    if (!state.connected) return;
    
    // Poll controller state
    state.leftStickX = SDL_GetGamepadAxis(controller, SDL_GAMEPAD_AXIS_LEFTX);
    state.leftStickY = SDL_GetGamepadAxis(controller, SDL_GAMEPAD_AXIS_LEFTY);
    state.rightStickX = SDL_GetGamepadAxis(controller, SDL_GAMEPAD_AXIS_RIGHTX);
    state.rightStickY = SDL_GetGamepadAxis(controller, SDL_GAMEPAD_AXIS_RIGHTY);
    state.rightTrigger = SDL_GetGamepadAxis(controller, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
    state.leftTrigger = SDL_GetGamepadAxis(controller, SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
    
    // Apply deadzone
    auto applyDeadzone = [](float val, int deadzone) -> float {
        if (val > -deadzone && val < deadzone) return 0.0f;
        return val / 32767.0f;
    };
    
    state.leftStickX = applyDeadzone(state.leftStickX, state.deadzone);
    state.leftStickY = applyDeadzone(state.leftStickY, state.deadzone);
    state.rightStickX = applyDeadzone(state.rightStickX, state.deadzone);
    state.rightStickY = applyDeadzone(state.rightStickY, state.deadzone);
    state.rightTrigger = state.rightTrigger / 32767.0f;
    state.leftTrigger = state.leftTrigger / 32767.0f;
}
