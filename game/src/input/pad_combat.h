// pad_combat.h - the gamepad in a fight: what each button does (pure)
//
// Every action has a button of its own choice (options, KEY BINDINGS,
// GAMEPAD). The triggers count as buttons too. START and BACK pause and
// cannot be bound, the sticks always move and aim. Sprint lasts until the
// stick is let go, crouch until it is pressed again: by default they are
// the pressed sticks, which cannot be pushed and held down at once for long.
#pragma once
#include <SDL3/SDL.h>
#include <string>

namespace PadCombat {

enum class Action {
    NONE, FIRE, ALT, JUMP, WEAPON_PREV, WEAPON_NEXT, SPRINT, CROUCH,
    BLAST, SLOW, SHIELD,        // Arena
    SCAN, EMP, NUKE, CLOAK      // Ghost
};

// What can be bound, in the options page's order. ALT is the right mouse
// button: ADS for Ghost, the beam for Arena's Lightning Gun. The specials
// share their buttons between Arena and Ghost.
enum Slot {
    FIRE, FIRE2, ALT, JUMP, PREV, NEXT, SPRINT, CROUCH,
    SPECIAL1, SPECIAL2, SPECIAL3, SPECIAL4, SLOT_COUNT
};

// The triggers are axes for SDL. Numbers well past its buttons, as they
// are written to the options file.
constexpr int TRIGGER_L = 100, TRIGGER_R = 101;

inline bool bindable(int b) {
    if (b == TRIGGER_L || b == TRIGGER_R) return true;
    return b >= 0 && b < SDL_GAMEPAD_BUTTON_COUNT && b != SDL_GAMEPAD_BUTTON_START &&
           b != SDL_GAMEPAD_BUTTON_BACK && b != SDL_GAMEPAD_BUTTON_GUIDE;
}

struct Binds {
    int b[SLOT_COUNT] = {
        TRIGGER_R, SDL_GAMEPAD_BUTTON_SOUTH, TRIGGER_L, SDL_GAMEPAD_BUTTON_EAST,
        SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
        SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK,
        SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH,
        SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER
    };
    int slotOf(int button) const {
        for (int i = 0; i < SLOT_COUNT; i++) if (b[i] == button) return i;
        return -1;
    }
    // Two actions trade places when the button is taken, so none is ever
    // left without one. false: this button cannot be bound.
    bool set(int slot, int button) {
        if (slot < 0 || slot >= SLOT_COUNT || !bindable(button)) return false;
        const int other = slotOf(button);
        if (other >= 0) b[other] = b[slot];
        b[slot] = button;
        return true;
    }
    // From a file: anything unknown or double there, and all are default.
    void sanitize() {
        for (int i = 0; i < SLOT_COUNT; i++)
            if (!bindable(b[i]) || slotOf(b[i]) != i) { *this = Binds(); return; }
    }
};

// Names in the options file.
inline const char* slotKey(int slot) {
    static const char* const k[SLOT_COUNT] = {
        "pad_fire", "pad_fire2", "pad_alt", "pad_jump", "pad_prev", "pad_next", "pad_sprint",
        "pad_crouch", "pad_special1", "pad_special2", "pad_special3", "pad_special4"};
    return slot >= 0 && slot < SLOT_COUNT ? k[slot] : "";
}

inline Action actionFor(const Binds& binds, int button, bool ghost) {
    switch (binds.slotOf(button)) {
    case FIRE: case FIRE2: return Action::FIRE;
    case ALT: return Action::ALT;
    case JUMP: return Action::JUMP;
    case PREV: return Action::WEAPON_PREV;
    case NEXT: return Action::WEAPON_NEXT;
    case SPRINT: return Action::SPRINT;
    case CROUCH: return Action::CROUCH;
    case SPECIAL1: return ghost ? Action::SCAN : Action::BLAST;
    case SPECIAL2: return ghost ? Action::EMP : Action::SLOW;
    case SPECIAL3: return ghost ? Action::NUKE : Action::SHIELD;
    case SPECIAL4: return ghost ? Action::CLOAK : Action::NONE;
    default: return Action::NONE;
    }
}

// Short enough for a special's box in the HUD.
inline const char* label(int button) {
    switch (button) {
    case SDL_GAMEPAD_BUTTON_SOUTH: return "A";
    case SDL_GAMEPAD_BUTTON_EAST: return "B";
    case SDL_GAMEPAD_BUTTON_WEST: return "X";
    case SDL_GAMEPAD_BUTTON_NORTH: return "Y";
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return "LB";
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return "RB";
    case TRIGGER_L: return "LT";
    case TRIGGER_R: return "RT";
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return "LS";
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return "RS";
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return "D-U";
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return "D-D";
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return "D-L";
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return "D-R";
    case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1: return "P1";
    case SDL_GAMEPAD_BUTTON_LEFT_PADDLE1: return "P2";
    case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2: return "P3";
    case SDL_GAMEPAD_BUTTON_LEFT_PADDLE2: return "P4";
    case SDL_GAMEPAD_BUTTON_TOUCHPAD: return "TP";
    case SDL_GAMEPAD_BUTTON_MISC1: return "M1";
    case SDL_GAMEPAD_BUTTON_MISC2: return "M2";
    case SDL_GAMEPAD_BUTTON_MISC3: return "M3";
    case SDL_GAMEPAD_BUTTON_MISC4: return "M4";
    case SDL_GAMEPAD_BUTTON_MISC5: return "M5";
    case SDL_GAMEPAD_BUTTON_MISC6: return "M6";
    default: return "?";
    }
}

// Written out where there is room.
inline std::string longLabel(int button, bool de) {
    switch (button) {
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return de ? "L-STICK DRUECKEN" : "L-STICK PRESSED";
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return de ? "R-STICK DRUECKEN" : "R-STICK PRESSED";
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return de ? "KREUZ HOCH" : "D-PAD UP";
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return de ? "KREUZ RUNTER" : "D-PAD DOWN";
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return de ? "KREUZ LINKS" : "D-PAD LEFT";
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return de ? "KREUZ RECHTS" : "D-PAD RIGHT";
    default: return label(button);
    }
}

// Both weapon buttons in one word.
inline std::string weaponLabel(const Binds& binds, bool de) {
    if (binds.b[PREV] == SDL_GAMEPAD_BUTTON_DPAD_LEFT && binds.b[NEXT] == SDL_GAMEPAD_BUTTON_DPAD_RIGHT)
        return de ? "KREUZ" : "D-PAD";
    return std::string(label(binds.b[PREV])) + "/" + label(binds.b[NEXT]);
}

// Who dies shooting or jumping must not leave the score unseen: Y leaves
// the game-over panel only while it does neither. BACK always does.
inline bool leavesWithY(const Binds& binds) {
    const int s = binds.slotOf(SDL_GAMEPAD_BUTTON_NORTH);
    return s != FIRE && s != FIRE2 && s != ALT && s != JUMP;
}

// A trigger as a button: down past ON, up again under OFF. Value 0..1.
constexpr float ON = 0.5f, OFF = 0.3f;
inline bool triggerDown(float v, bool was) { return was ? v > OFF : v > ON; }

// What is held on the pad in a fight.
struct Held {
    bool trigL = false, trigR = false;  // as buttons
    int fireBy = 0;                     // bit 0: FIRE, bit 1: FIRE2
    bool alt = false, jump = false;
    bool sprint = false, crouch = false;
    bool fire() const { return fireBy != 0; }
    void fireButton(int slot, bool down) {
        const int bit = slot == FIRE2 ? 2 : 1;
        fireBy = down ? fireBy | bit : fireBy & ~bit;
    }
    // Every frame, with the left stick's deflection: sprint ends at rest.
    void stick(float x, float y) { if (x == 0.0f && y == 0.0f) sprint = false; }
};

}  // namespace PadCombat
