// test_gamepad.cpp - GamepadInput without a pad (replaces test_coop:
// coop was removed in the 2026-12-11 feature audit).
#include <cstdio>
#include "../src/input/gamepad.h"

int main() {
    int failed = 0;
    auto check = [&](const char* name, bool ok) {
        printf("  [%s] %s\n", ok ? "PASS" : "FAIL", name);
        if (!ok) failed++;
    };
    GamepadInput::State& s = GamepadInput::get();
    check("default_deadzone", s.deadzone == 8000);
    check("not_connected_before_init", !s.connected);
    GamepadInput::update();  // no pad: leaves the sticks at rest
    check("update_without_pad", s.leftStickX == 0 && s.rightStickY == 0 && s.rightTrigger == 0);
    SDL_Event ev{};
    ev.type = SDL_EVENT_GAMEPAD_REMOVED;
    ev.gdevice.which = 12345;
    GamepadInput::handleDeviceEvent(ev);  // removing an unknown pad is harmless
    check("remove_unknown_pad", !s.connected);
    GamepadInput::shutdown();
    printf("=== Gamepad Tests: %d failed ===\n", failed);
    return failed ? 1 : 0;
}
