// pad_combat.h - the gamepad in a fight: what each button does (pure)
//
// RT fires as on every pad; A did before the triggers worked and still
// does. LT is the right mouse button: ADS for Ghost, the beam for Arena's
// Lightning Gun. Sprint (left stick pressed) lasts until the stick is let
// go, crouch (right stick pressed) until it is pressed again: a stick
// cannot be pushed and held down at once for long.
#pragma once
#include <SDL3/SDL.h>

namespace PadCombat {

enum class Action {
    NONE, FIRE, JUMP, WEAPON_PREV, WEAPON_NEXT, SPRINT, CROUCH,
    BLAST, SLOW, SHIELD,        // Arena
    SCAN, EMP, NUKE, CLOAK      // Ghost
};

inline Action actionFor(int button, bool ghost) {
    switch (button) {
    case SDL_GAMEPAD_BUTTON_SOUTH: return Action::FIRE;
    case SDL_GAMEPAD_BUTTON_EAST: return Action::JUMP;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return Action::WEAPON_PREV;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return Action::WEAPON_NEXT;
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return Action::SPRINT;
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return Action::CROUCH;
    case SDL_GAMEPAD_BUTTON_WEST: return ghost ? Action::SCAN : Action::BLAST;
    case SDL_GAMEPAD_BUTTON_NORTH: return ghost ? Action::EMP : Action::SLOW;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return ghost ? Action::NUKE : Action::SHIELD;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return ghost ? Action::CLOAK : Action::NONE;
    default: return Action::NONE;
    }
}

// Labels of the specials' boxes, in the HUD's order.
inline const char* specialLabel(int slot) {
    static const char* const l[] = {"X", "Y", "RB", "LB"};
    return slot >= 0 && slot < 4 ? l[slot] : "";
}

// A trigger as a button: down past ON, up again under OFF. Value 0..1.
constexpr float ON = 0.5f, OFF = 0.3f;
inline bool triggerDown(float v, bool was) { return was ? v > OFF : v > ON; }

// What is held on the pad in a fight.
struct Held {
    bool fireA = false, fireRT = false, altLT = false;
    bool sprint = false, crouch = false;
    bool fire() const { return fireA || fireRT; }
    // Every frame, with the left stick's deflection: sprint ends at rest.
    void stick(float x, float y) { if (x == 0.0f && y == 0.0f) sprint = false; }
};

}  // namespace PadCombat
