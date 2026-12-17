// map_items.h - Pickups placed on OpenArena maps (map mode)
//
// The item_* / weapon_* entities of a map become pickups: health, armor,
// weapons and the quad. Arena already carries every weapon and the game
// has no ammo, so a weapon pickup takes WEAPON_RECHARGE seconds off the
// special cooldowns and the quad recharges them all. Respawn times are
// Q3's deathmatch values, except weapons (Q3: 5 s), which would make
// the specials near endless. Pure logic: game (map_item_system) and the
// playtest sim share it; unit-tested in tests/test_map_items.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include "core/game_math.h"

namespace MapItems {

enum class Kind { HealthSmall, Health, HealthLarge, HealthMega, ArmorShard, ArmorCombat, ArmorBody, Weapon, Quad };

constexpr float ARMOR_MAX = 100.0f;
constexpr float ARMOR_PROTECTION = 0.66f;  // share of each hit armor takes (Q3)
constexpr float WEAPON_RECHARGE = 5.0f;    // seconds off every special cooldown
constexpr float PICKUP_RADIUS = 0.95f;     // feet distance (Q3: 15 + 15 u boxes)
constexpr float PICKUP_HEIGHT = 1.5f;

// Classname -> kind. False for ammo, holdables, team items and the rest.
inline bool kindFromClass(const std::string& cn, Kind& k) {
    if (cn == "item_health_small") k = Kind::HealthSmall;
    else if (cn == "item_health") k = Kind::Health;
    else if (cn == "item_health_large") k = Kind::HealthLarge;
    else if (cn == "item_health_mega") k = Kind::HealthMega;
    else if (cn == "item_armor_shard") k = Kind::ArmorShard;
    else if (cn == "item_armor_combat") k = Kind::ArmorCombat;
    else if (cn == "item_armor_body") k = Kind::ArmorBody;
    else if (cn == "item_quad") k = Kind::Quad;
    else if (cn.rfind("weapon_", 0) == 0) k = Kind::Weapon;
    else return false;
    return true;
}

inline float respawnTime(Kind k) {
    switch (k) {
    case Kind::HealthSmall: case Kind::Health: case Kind::HealthLarge: return 35.0f;
    case Kind::HealthMega: return 35.0f;
    case Kind::ArmorShard: case Kind::ArmorCombat: case Kind::ArmorBody: return 25.0f;
    case Kind::Weapon: return 30.0f;
    case Kind::Quad: return 120.0f;
    }
    return 30.0f;
}

inline bool isHealth(Kind k) { return k <= Kind::HealthMega; }
inline bool isArmor(Kind k) { return k >= Kind::ArmorShard && k <= Kind::ArmorBody; }

// ASCII upper case for the HUD (menu font): "+25 HEALTH".
inline std::string pickupText(Kind k, bool de) {
    switch (k) {
    case Kind::HealthSmall: return de ? "+5 GESUNDHEIT" : "+5 HEALTH";
    case Kind::Health: return de ? "+25 GESUNDHEIT" : "+25 HEALTH";
    case Kind::HealthLarge: return de ? "+50 GESUNDHEIT" : "+50 HEALTH";
    case Kind::HealthMega: return de ? "MEGA-GESUNDHEIT" : "MEGA HEALTH";
    case Kind::ArmorShard: return de ? "+5 RÜSTUNG" : "+5 ARMOR";
    case Kind::ArmorCombat: return de ? "+50 RÜSTUNG" : "+50 ARMOR";
    case Kind::ArmorBody: return de ? "+100 RÜSTUNG" : "+100 ARMOR";
    case Kind::Weapon: return de ? "SPEZIAL SCHNELLER BEREIT" : "SPECIALS RECHARGED 5S";
    case Kind::Quad: return de ? "SPEZIAL VOLL GELADEN" : "SPECIALS FULLY CHARGED";
    }
    return "";
}

// What a pickup does to the player. Health caps at maxHealth (the small
// pack and the mega one allow up to +50 over it, as Q3's overheal that
// the game keeps for the wave); armor caps at ARMOR_MAX. Returns false
// (the item stays) when it would do nothing.
struct Player {
    float health = 100.0f, maxHealth = 100.0f, armor = 0.0f;
    bool hasCooldowns = false;  // any special recharging (weapons/quad)
};

inline bool apply(Kind k, Player& p) {
    auto heal = [&](float amount, float cap) {
        if (p.health >= cap) return false;
        p.health = std::min(cap, p.health + amount);
        return true;
    };
    auto armor = [&](float amount) {
        if (p.armor >= ARMOR_MAX) return false;
        p.armor = std::min(ARMOR_MAX, p.armor + amount);
        return true;
    };
    switch (k) {
    case Kind::HealthSmall: return heal(5.0f, p.maxHealth + 50.0f);
    case Kind::Health: return heal(25.0f, p.maxHealth);
    case Kind::HealthLarge: return heal(50.0f, p.maxHealth);
    case Kind::HealthMega: return heal(100.0f, p.maxHealth + 50.0f);
    case Kind::ArmorShard: return armor(5.0f);
    case Kind::ArmorCombat: return armor(50.0f);
    case Kind::ArmorBody: return armor(100.0f);
    case Kind::Weapon: case Kind::Quad: return p.hasCooldowns;
    }
    return false;
}

// A hit of `damage` with `armor`: armor takes ARMOR_PROTECTION of it (up
// to what is left, rounded up as Q3), the rest is returned for health.
inline float absorb(float& armor, float damage) {
    if (armor <= 0.0f || damage <= 0.0f) return damage;
    const float save = std::min(armor, std::ceil(damage * ARMOR_PROTECTION));
    armor -= save;
    return damage - save;
}

struct Item {
    Kind kind = Kind::Health;
    Vec3 pos;              // feet: on the floor (or where it floats)
    float respawn = 0.0f;  // > 0: taken, seconds until it is back
    bool available() const { return respawn <= 0.0f; }
};

inline void update(std::vector<Item>& items, float dt) {
    for (auto& it : items)
        if (it.respawn > 0.0f) it.respawn = std::max(0.0f, it.respawn - dt);
}

// Index of an available item the body at `feet` stands on, or -1.
inline int touching(const std::vector<Item>& items, const Vec3& feet) {
    for (size_t i = 0; i < items.size(); i++) {
        const Item& it = items[i];
        if (!it.available()) continue;
        const float dx = it.pos.x - feet.x, dz = it.pos.z - feet.z;
        if (dx * dx + dz * dz > PICKUP_RADIUS * PICKUP_RADIUS) continue;
        if (std::fabs(it.pos.y - feet.y) > PICKUP_HEIGHT) continue;
        return (int)i;
    }
    return -1;
}

// Tries the pickup the body stands on: applies it and starts its respawn.
// Returns its index, or -1 (nothing there, or it would do nothing).
inline int pickUp(std::vector<Item>& items, const Vec3& feet, Player& p) {
    const int i = touching(items, feet);
    if (i < 0 || !apply(items[(size_t)i].kind, p)) return -1;
    items[(size_t)i].respawn = respawnTime(items[(size_t)i].kind);
    return i;
}

// Nearest available item i with want(i), by straight distance (the sim
// walks there along the nav graph), or -1. By index, for callers that
// keep their own state per item.
template <class Pred>
inline int nearestIf(const std::vector<Item>& items, const Vec3& from, Pred want) {
    int best = -1;
    float bestD = 1e30f;
    for (size_t i = 0; i < items.size(); i++) {
        if (!items[i].available() || !want(i)) continue;
        const float dx = items[i].pos.x - from.x, dy = items[i].pos.y - from.y,
                    dz = items[i].pos.z - from.z;
        const float d = dx * dx + dy * dy * 4.0f + dz * dz;  // other floors count more
        if (d < bestD) { bestD = d; best = (int)i; }
    }
    return best;
}

// The same with want(kind).
template <class Pred>
inline int nearest(const std::vector<Item>& items, const Vec3& from, Pred want) {
    return nearestIf(items, from, [&](size_t i) { return want(items[i].kind); });
}

}  // namespace MapItems
