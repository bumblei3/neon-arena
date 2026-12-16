// weapons.h - Weapon system
#pragma once
#include "core/game.h"

// Weapon functions - operate on Game reference
void fireRailgun(Game& game);
void fireLightning(Game& game);
void firePlasma(Game& game);
void fireGhost(Game& game);
void stunAroundKill(Game& game, const Vec3& at);  // Saboteur path (weapon_spec.h)
void railHitRefund(Game& game);     // the hit after it returns the HP
void railMissFeedback(Game& game);  // Feedback Loop overclock bug
void updateWeapons(float dt, Game& game);
void renderLightning(Game& game);
void renderShockRings(Game& game);
Vec3 weaponSparkColor(WeaponType weapon);
void switchWeapon(Game& game, WeaponType w);
void findLightningTargets(Vec3 pos, Game& game, std::vector<Entity*>& targets);
