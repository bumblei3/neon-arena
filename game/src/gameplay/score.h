// score.h - Score system
#pragma once
#include "core/game.h"

// Score / combo / multiplier
void updateScore(float dt, Game& game);
void raiseHighScore(Game& game);
void addScore(Game& game, int points);
void saveHighScore(Game& game);
void loadHighScore(Game& game);

// Kill feed
void addKillFeed(Game& game, const std::string& text, Vec3 color);
void updateKillFeed(float dt, Game& game);
void renderKillFeed(Game& game);

// Damage numbers
// The player deals damage to a bot: health down, and a number over it.
// Kills are up to the caller (registerBotKill).
void hurtBot(Game& game, Entity& bot, float damage);
void updateDamageNumbers(float dt, Game& game);
void renderDamageNumbers(Game& game);
