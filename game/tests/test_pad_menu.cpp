// Tests for the gamepad: menus (input/pad_menu.h) and fights (pad_combat.h).
#include "input/pad_combat.h"
#include "input/pad_menu.h"
#include <cstdio>
#include <initializer_list>

static int fails = 0, passes = 0;
#define TEST(name, cond) do { if (cond) { passes++; printf("  [PASS] %s\n", name); } \
    else { fails++; printf("  [FAIL] %s\n", name); } } while (0)

int main() {
    using namespace PadMenu;
    const int A = SDL_GAMEPAD_BUTTON_SOUTH, B = SDL_GAMEPAD_BUTTON_EAST, X = SDL_GAMEPAD_BUTTON_WEST,
              Y = SDL_GAMEPAD_BUTTON_NORTH, START = SDL_GAMEPAD_BUTTON_START, BACK = SDL_GAMEPAD_BUTTON_BACK,
              UP = SDL_GAMEPAD_BUTTON_DPAD_UP, DOWN = SDL_GAMEPAD_BUTTON_DPAD_DOWN,
              LEFT = SDL_GAMEPAD_BUTTON_DPAD_LEFT, RIGHT = SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
              LB = SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, RB = SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER;
    const SDL_Keycode NONE = SDLK_UNKNOWN;

    printf("\n[Buttons]\n");
    TEST("menu_select_back", keyFor(Screen::MENU, A) == SDLK_RETURN && keyFor(Screen::MENU, B) == SDLK_ESCAPE);
    TEST("menu_dpad", keyFor(Screen::MENU, UP) == SDLK_UP && keyFor(Screen::MENU, DOWN) == SDLK_DOWN &&
                          keyFor(Screen::MENU, LEFT) == SDLK_LEFT && keyFor(Screen::MENU, RIGHT) == SDLK_RIGHT);
    TEST("pages_only_in_lists", keyFor(Screen::LIST, LB) == SDLK_PAGEUP && keyFor(Screen::LIST, RB) == SDLK_PAGEDOWN &&
                                    keyFor(Screen::LIST, X) == SDLK_N && keyFor(Screen::MENU, LB) == NONE && keyFor(Screen::MENU, X) == NONE);
    TEST("pause", keyFor(Screen::PAUSED, START) == SDLK_ESCAPE && keyFor(Screen::PAUSED, B) == SDLK_ESCAPE &&
                      keyFor(Screen::PAUSED, Y) == SDLK_Q);
    TEST("game_over_not_by_fire_or_jump", keyFor(Screen::GAME_OVER, A) == NONE && keyFor(Screen::GAME_OVER, B) == NONE &&
                                              keyFor(Screen::GAME_OVER, START) == SDLK_SPACE && keyFor(Screen::GAME_OVER, Y) == SDLK_ESCAPE);
    TEST("tutorial_end", keyFor(Screen::TUTORIAL_DONE, START) == SDLK_RETURN && keyFor(Screen::TUTORIAL_DONE, A) == NONE);
    TEST("capture_only_cancels", keyFor(Screen::CAPTURE, B) == SDLK_ESCAPE && keyFor(Screen::CAPTURE, A) == NONE && keyFor(Screen::CAPTURE, UP) == NONE);
    bool free = true;
    for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; b++) if (b != BACK) free = free && keyFor(Screen::PLAYING, b) == NONE;
    TEST("play_keeps_its_buttons", free && keyFor(Screen::PLAYING, BACK) == SDLK_ESCAPE);

    printf("\n[Stick]\n");
    TEST("at_rest", stickButton(0, 0, -1) == -1 && stickButton(0.5f, -0.5f, -1) == -1);
    TEST("directions", stickButton(0, -1, -1) == UP && stickButton(0, 1, -1) == DOWN && stickButton(-1, 0, -1) == LEFT && stickButton(1, 0, -1) == RIGHT);
    TEST("held_until_off", stickButton(0, 0.5f, DOWN) == DOWN && stickButton(0, 0.3f, DOWN) == -1);
    TEST("turns_over", stickButton(0, -0.9f, DOWN) == UP);

    printf("\n[Repeat]\n");
    Nav n;
    n.press(DOWN, 1000);
    TEST("waits_first", n.due(1399) == -1 && n.due(1400) == DOWN);
    TEST("then_steady", n.due(1401) == -1 && n.due(1400 + Nav::EVERY) == DOWN);
    n.release(UP);
    TEST("other_release_ignored", n.due(5000) == DOWN);
    n.release(DOWN);
    TEST("release_stops", n.due(9000) == -1);
    n.press(A, 0);
    TEST("select_never_repeats", n.due(9000) == -1);

    printf("\n[Fight]\n");
    using Action = PadCombat::Action;
    using PadCombat::actionFor;
    TEST("arena_specials", actionFor(X, false) == Action::BLAST && actionFor(Y, false) == Action::SLOW && actionFor(RB, false) == Action::SHIELD);
    TEST("ghost_specials", actionFor(X, true) == Action::SCAN && actionFor(Y, true) == Action::EMP &&
                               actionFor(RB, true) == Action::NUKE && actionFor(LB, true) == Action::CLOAK);
    TEST("fire_and_jump", actionFor(A, false) == Action::FIRE && actionFor(B, true) == Action::JUMP);
    bool clash = false;
    for (bool ghost : {false, true})
        for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; b++)
            for (int c = b + 1; c < SDL_GAMEPAD_BUTTON_COUNT; c++)
                if (actionFor(b, ghost) != Action::NONE && actionFor(b, ghost) == actionFor(c, ghost)) clash = true;
    TEST("one_button_per_action", !clash && actionFor(START, false) == Action::NONE && actionFor(BACK, false) == Action::NONE);
    TEST("trigger_hysteresis", !PadCombat::triggerDown(0.4f, false) && PadCombat::triggerDown(0.6f, false) &&
                                   PadCombat::triggerDown(0.4f, true) && !PadCombat::triggerDown(0.2f, true));
    PadCombat::Held h;
    h.fireA = h.fireRT = true;
    h.fireA = false;
    TEST("either_button_fires", h.fire());
    h.sprint = h.crouch = true;
    h.stick(0.0f, -0.5f);
    const bool on = h.sprint;
    h.stick(0.0f, 0.0f);
    TEST("sprint_ends_at_rest", on && !h.sprint && h.crouch);

    printf("\n%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
