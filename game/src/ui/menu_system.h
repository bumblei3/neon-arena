// menu_system.h - Menu navigation and item management (extracted from game.cpp)
#pragma once
#include <SDL3/SDL.h>
#include <vector>
#include <string>

class Game;

// What a main-menu row does (Game::menuActions, parallel to menuItems).
enum MenuAction { MA_CONTINUE, MA_ARENA, MA_GHOST, MA_DAILY, MA_TUTORIAL, MA_MAP, MA_OPTIONS, MA_ACHIEVEMENTS, MA_HELP, MA_QUIT };

// Menu label of a map choice: "" -> flat arena, else the map name.
std::string mapChoiceLabel(const std::string& map, bool german);

// MenuSystem owns menu navigation logic (item list, selection, activation).
// State (menuItems, menuSelection) stays on Game — renderer and savegame
// read those fields directly. Same state-on-Game split as the other
// extracted systems.
class MenuSystem {
public:
    void updateItems(Game& game);
    void handleInput(Game& game, SDL_Event& event);
};
