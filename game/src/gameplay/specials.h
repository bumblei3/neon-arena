#ifndef SPECIALS_H
#define SPECIALS_H

class Game;
struct Entity;
struct Vec3;
#include "gameplay/death_cause.h"
enum class WeaponType;

// --- Arena specials ---
void activateNuclearBlast(Game& game);
void activateTimeSlow(Game& game);
void activateShield(Game& game);

// --- Ghost specials ---
void addGhostEnergy(Game& game, float amount);
bool spendGhostEnergy(Game& game, float amount);
void activateScannerSweep(Game& game);
void activateEMPBlast(Game& game);
void activateTacNuke(Game& game);
void cancelNukePaint(Game& game);
void detonateTacNuke(Game& game);
void activateCloak(Game& game);
void breakCloak(Game& game);
void grantKillCloak(Game& game);
// from: world position the damage came from (bot, shot origin, nuke);
// shown as a HUD hit-direction arc. nullptr: no direction.
// cause: what dealt it, named on the game-over panel if it was fatal.
void chainBlast(Game& game, Vec3 at);  // Chain Reaction overclock
void botHitLanded(Game& game, int botIndex);
// Health the bot started with, also for split, summoned and loaded ones.
float botFullHealth(const Game& game, const Entity& bot);
void applyMirrorHits(Game& game);
// True when the hit got through (no shield, no phase).
bool notifyPlayerHit(Game& game, float damage, const Vec3* from = nullptr,
                     DeathCause::HitCause cause = DeathCause::HitCause::Unknown);
void registerBotKill(Game& game, Entity& bot, WeaponType weapon, bool ambush, const char* feedOverride = nullptr);

// --- Per-frame update for specials / cooldowns ---
void updateSpecials(float dt, Game& game);

// --- Rendering ---
void renderSpecialEffects(Game& game);
void renderSpecialsHUD(Game& game);
void updateSpecialsHUD(Game& game, float dt);  // ready flashes and the tip

#endif // SPECIALS_H
