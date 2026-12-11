// hud.h - HUD rendering functions for neon arena prototype
#pragma once
#include "core/game.h"

void renderHUD(Game& game);
void renderMinimap(Game& game);
void renderUpgradeMenu(Game& game);
void handleUpgradeInput(Game& game, SDL_Event& event);
void applyUpgrade(Game& game, int selection);
void moveUpgradeSelection(Game& game, int dir);  // shop rows, wrapping
void resetUpgrades(Game& game);
