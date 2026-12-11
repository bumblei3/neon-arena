// test_map_items.cpp - Map pickups (map_items.h)
#include <cstdio>
#include <cmath>
#include <vector>
#include "../src/world/map_items.h"

static int testsPassed = 0, testsFailed = 0;
#define TEST(name, expr) do { \
    bool ok_ = (expr); \
    printf("  [%s] %s\n", ok_ ? "PASS" : "FAIL", name); \
    if (ok_) testsPassed++; else testsFailed++; \
} while (0)

using namespace MapItems;

int main() {
    printf("\n=== Map Item Tests ===\n");
    Kind k;
    TEST("class_health", kindFromClass("item_health", k) && k == Kind::Health);
    TEST("class_mega", kindFromClass("item_health_mega", k) && k == Kind::HealthMega);
    TEST("class_armor_body", kindFromClass("item_armor_body", k) && k == Kind::ArmorBody);
    TEST("class_weapon", kindFromClass("weapon_railgun", k) && k == Kind::Weapon);
    TEST("class_quad", kindFromClass("item_quad", k) && k == Kind::Quad);
    TEST("ammo_ignored", !kindFromClass("ammo_slugs", k) && !kindFromClass("holdable_medkit", k) &&
                         !kindFromClass("item_haste", k));
    TEST("respawn_times", respawnTime(Kind::Health) == 35.0f && respawnTime(Kind::ArmorCombat) == 25.0f &&
                          respawnTime(Kind::Quad) == 120.0f);

    // Health: capped at max (small and mega up to +50 over it); a full
    // player leaves a normal pack lying.
    Player p;
    p.health = 60.0f;
    TEST("health_heals_25", apply(Kind::Health, p) && p.health == 85.0f);
    TEST("large_caps_at_max", apply(Kind::HealthLarge, p) && p.health == 100.0f);
    TEST("full_player_leaves_health", !apply(Kind::Health, p) && p.health == 100.0f);
    TEST("small_overheals", apply(Kind::HealthSmall, p) && p.health == 105.0f);
    TEST("mega_caps_at_max_plus_50", apply(Kind::HealthMega, p) && p.health == 150.0f &&
                                     !apply(Kind::HealthMega, p));

    // Armor: capped at ARMOR_MAX.
    Player a;
    TEST("combat_armor", apply(Kind::ArmorCombat, a) && a.armor == 50.0f);
    TEST("body_armor_caps", apply(Kind::ArmorBody, a) && a.armor == ARMOR_MAX && !apply(Kind::ArmorShard, a));

    // Weapons / quad only when a special is recharging.
    Player w;
    TEST("weapon_needs_cooldown", !apply(Kind::Weapon, w) && !apply(Kind::Quad, w));
    w.hasCooldowns = true;
    TEST("weapon_with_cooldown", apply(Kind::Weapon, w) && apply(Kind::Quad, w));

    // Armor takes 2/3 of a hit (rounded up), the rest goes to health.
    float armor = 50.0f;
    float rest = absorb(armor, 15.0f);
    TEST("armor_absorbs_two_thirds", armor == 40.0f && rest == 5.0f);
    armor = 3.0f;
    rest = absorb(armor, 15.0f);
    TEST("armor_runs_out", armor == 0.0f && rest == 12.0f);
    TEST("no_armor_full_damage", absorb(armor, 10.0f) == 10.0f);

    // Pickup: touching, respawn clock, back after it.
    std::vector<Item> items(2);
    items[0].kind = Kind::Health;
    items[0].pos = Vec3(5, 0, 5);
    items[1].kind = Kind::ArmorShard;
    items[1].pos = Vec3(5, 4, 5);  // the floor above
    Player q;
    q.health = 50.0f;
    TEST("not_touching_far", touching(items, Vec3(7, 0, 5)) < 0);
    TEST("touching_near", touching(items, Vec3(5.5f, 0, 5.3f)) == 0);
    TEST("pickup_applies", pickUp(items, Vec3(5.5f, 0, 5), q) == 0 && q.health == 75.0f &&
                           !items[0].available() && items[0].respawn == 35.0f);
    TEST("taken_item_not_touched", touching(items, Vec3(5, 0, 5)) < 0);
    update(items, 34.0f);
    TEST("still_respawning", !items[0].available());
    update(items, 2.0f);
    TEST("respawned", items[0].available() && items[0].respawn == 0.0f);
    Player full;
    TEST("full_player_leaves_it", pickUp(items, Vec3(5, 0, 5), full) < 0 && items[0].available());
    TEST("other_floor_separate", touching(items, Vec3(5, 4, 5)) == 1);

    // nearest(): only available ones of the wanted kind.
    TEST("nearest_health", nearest(items, Vec3(0, 0, 0), isHealth) == 0);
    items[0].respawn = 10.0f;
    TEST("nearest_skips_taken", nearest(items, Vec3(0, 0, 0), isHealth) < 0 &&
                                nearest(items, Vec3(0, 0, 0), isArmor) == 1);

    // HUD texts: ASCII upper case, both languages.
    bool ascii = true;
    for (int i = 0; i <= (int)Kind::Quad; i++)
        for (bool de : {false, true})
            for (char c : pickupText((Kind)i, de))
                if ((unsigned char)c > 127 || (c >= 'a' && c <= 'z')) ascii = false;
    TEST("texts_ascii_upper", ascii);

    printf("\n=== Results: %d passed, %d failed ===\n", testsPassed, testsFailed);
    return testsFailed > 0 ? 1 : 0;
}
