// menu_system.cpp - Menu navigation implementation
// Extracted from Game::updateMenuItems and Game::handleMenuInput in game.cpp.
// State (menuItems, menuSelection) stays on Game.
#include "ui/menu_system.h"
#include "core/game.h"
#include "core/savegame.h"

std::string mapChoiceLabel(const std::string& map, bool german) {
    if (map.empty()) return german ? "NEON-ARENA" : "NEON ARENA";
    std::string up = map;
    for (auto& c : up) c = (char)toupper((unsigned char)c);
    return up;
}

void MenuSystem::updateItems(Game& game) {
    game.menuItems.clear();
    game.menuActions.clear();
    auto add = [&](int action, const std::string& label) {
        game.menuActions.push_back(action);
        game.menuItems.push_back(label);
    };
    const bool hasSave = SavegameManager::exists();
    if (hasSave) add(MA_CONTINUE, game.tr("Continue", "Weiterspielen"));
    add(MA_ARENA, hasSave ? game.tr("New Arena", "Neue Arena") : game.tr("Start Arena", "Arena starten"));
    add(MA_GHOST, hasSave ? game.tr("New Ghost", "Neuer Ghost") : game.tr("Start Ghost", "Ghost starten"));
    add(MA_DAILY, game.tr("Daily Challenge", "Tages-Challenge"));
    add(MA_TUTORIAL, game.tr("Tutorial", "Tutorial"));
    add(MA_MAP, std::string(game.tr("Map: ", "Karte: ")) + mapChoiceLabel(game.chosenMap, game.german));
    add(MA_OPTIONS, game.tr("Options", "Optionen"));
    add(MA_ACHIEVEMENTS, game.tr("Achievements", "Erfolge"));
    add(MA_HELP, game.tr("Help", "Hilfe"));
    add(MA_QUIT, game.tr("Quit", "Beenden"));
    if (game.menuSelection >= (int)game.menuItems.size()) game.menuSelection = 0;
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
        if (game.menuSelection < 0 || game.menuSelection >= (int)game.menuActions.size()) return;
        const bool hasSave = SavegameManager::exists();
        switch (game.menuActions[(size_t)game.menuSelection]) {
        case MA_CONTINUE:
            // Savegames are flat-arena only (map mode does not save).
            game.unloadMap();
            game.clearDaily();
            if (SavegameManager::load(game)) {
                game.loadout = (game.currentWeapon == WeaponType::GHOST_SNIPER)
                    ? Loadout::GHOST : Loadout::ARENA;
                game.adsHeld = false;
                game.state = GameState::PLAYING;
                SDL_SetWindowRelativeMouseMode(game.window_, true);
            }
            break;
        case MA_ARENA:
        case MA_GHOST: {
            const Loadout kit = game.menuActions[(size_t)game.menuSelection] == MA_GHOST
                                    ? Loadout::GHOST : Loadout::ARENA;
            if (!game.applyMapChoice()) {  // map failed: stay in the menu
                game.updateMenuItems();
                break;
            }
            if (hasSave) {
                // The saved run ends here, unfinished; it may be from an
                // earlier session, so its numbers come from the file.
                RunResults::Run left;
                if (SavegameManager::readRun(left)) game.keepRun(left, false);
                game.runTotals.skip = 1;
                SavegameManager::remove();
            }
            game.startNewRun(kit);
            break;
        }
        case MA_DAILY:
            game.openDaily();
            break;
        case MA_TUTORIAL:
            game.startTutorial();  // flat arena; a savegame is left alone
            break;
        case MA_MAP:
            game.openMapSelect();
            break;
        case MA_OPTIONS:
            game.state = GameState::OPTIONS;
            game.menuSelection = 0; // always enter options on the first row
            game.bindingPage = false;
            game.bindingCapture = -1;
            break;
        case MA_ACHIEVEMENTS:
            game.openAchievements();
            break;
        case MA_HELP:
            game.state = GameState::HELP;
            break;
        case MA_QUIT:
            game.running = false;
            break;
        }
    }
}
