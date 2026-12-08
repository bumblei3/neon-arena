// menu_system.cpp - Menu navigation implementation
// Extracted from Game::updateMenuItems and Game::handleMenuInput in game.cpp.
// State (menuItems, menuSelection) stays on Game.
#include "menu_system.h"
#include "game.h"
#include "savegame.h"

void MenuSystem::updateItems(Game& game) {
    game.menuItems.clear();
    if (SavegameManager::exists()) {
        game.menuItems.push_back(game.tr("Continue", "Weiterspielen"));
        game.menuItems.push_back(game.tr("New Arena", "Neue Arena"));
        game.menuItems.push_back(game.tr("New Ghost", "Neuer Ghost"));
        game.menuItems.push_back(game.tr("Sensitivity", "Optionen"));
        game.menuItems.push_back(game.tr("Help", "Hilfe"));
        game.menuItems.push_back(game.tr("Quit", "Beenden"));
    } else {
        game.menuItems.push_back(game.tr("Start Arena", "Arena starten"));
        game.menuItems.push_back(game.tr("Start Ghost", "Ghost starten"));
        game.menuItems.push_back(game.tr("Sensitivity", "Optionen"));
        game.menuItems.push_back(game.tr("Help", "Hilfe"));
        game.menuItems.push_back(game.tr("Quit", "Beenden"));
    }
}

void MenuSystem::handleInput(Game& game, SDL_Event& event) {
    if (event.key.key == SDLK_UP || event.key.key == SDLK_W) {
        game.menuSelection--;
        if (game.menuSelection < 0) game.menuSelection = (int)game.menuItems.size() - 1;
        if (g_audio) g_audio->playMenuClick();
    } else if (event.key.key == SDLK_DOWN || event.key.key == SDLK_S) {
        game.menuSelection++;
        if (game.menuSelection >= (int)game.menuItems.size()) game.menuSelection = 0;
        if (g_audio) g_audio->playMenuClick();
    } else if (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE) {
        if (g_audio) g_audio->playMenuClick();
        bool hasSave = SavegameManager::exists();
        int continueIdx = hasSave ? 0 : -1;
        int arenaIdx = hasSave ? 1 : 0;
        int ghostIdx = hasSave ? 2 : 1;
        int optionsIdx = hasSave ? 3 : 2;
        int helpIdx = hasSave ? 4 : 3;
        int quitIdx = hasSave ? 5 : 4;

        if (game.menuSelection == continueIdx && continueIdx >= 0) {
            if (SavegameManager::load(game)) {
                game.loadout = (game.currentWeapon == WeaponType::GHOST_SNIPER)
                    ? Loadout::GHOST : Loadout::ARENA;
                game.adsHeld = false;
                game.state = GameState::PLAYING;
                SDL_SetWindowRelativeMouseMode(game.window_, true);
            }
        } else if (game.menuSelection == arenaIdx) {
            if (hasSave) SavegameManager::remove();
            game.startNewRun(Loadout::ARENA);
        } else if (game.menuSelection == ghostIdx) {
            if (hasSave) SavegameManager::remove();
            game.startNewRun(Loadout::GHOST);
        } else if (game.menuSelection == optionsIdx) {
            game.state = GameState::OPTIONS;
            game.menuSelection = 0; // always enter options on the first row
            game.bindingPage = false;
            game.bindingCapture = -1;
        } else if (game.menuSelection == helpIdx) {
            game.state = GameState::HELP;
        } else if (game.menuSelection == quitIdx) {
            game.running = false;
        }
    }
}
