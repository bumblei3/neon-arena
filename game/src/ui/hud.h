// hud.h - HUD rendering functions
#pragma once
#include "core/game.h"

void renderHUD(Game& game);
void renderMinimap(Game& game);
void renderUpgradeMenu(Game& game);
void handleUpgradeInput(Game& game, SDL_Event& event);
void applyUpgrade(Game& game, int selection);
void moveUpgradeSelection(Game& game, int dir);  // shop rows, wrapping
void stepUpgradeChoice(Game& game, int dir);  // LEFT/RIGHT in the shop
void resetUpgrades(Game& game);
