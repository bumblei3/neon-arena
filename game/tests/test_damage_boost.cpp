// test_damage_boost.cpp - DMG BOOST drop scales weapon damage (config.h)
#include <cstdio>
#include "../src/core/config.h"

static int passed = 0, failed = 0;
#define TEST(name, expr) do { bool ok_ = (expr); printf("  [%s] %s\n", ok_ ? "PASS" : "FAIL", name); \
    if (ok_) passed++; else failed++; } while (0)

int main() {
    printf("\n=== Damage Boost Tests ===\n");
    TEST("no_boost_full_scale_1", damageBoostScale(0.0f) == 1.0f && damageBoostScale(-0.5f) == 1.0f);
    TEST("boost_scales_damage", damageBoostScale(DAMAGE_BOOST_DURATION) == DAMAGE_BOOST_MULT &&
                                damageBoostScale(0.01f) == DAMAGE_BOOST_MULT);
    TEST("boost_is_a_boost", DAMAGE_BOOST_MULT > 1.0f && DAMAGE_BOOST_DURATION > 0.0f);
    // A railgun hit of RAILGUN_DAMAGE with the boost.
    TEST("railgun_hit_boosted", RAILGUN_DAMAGE * damageBoostScale(5.0f) == RAILGUN_DAMAGE * 1.5f);
    printf("\n=== Results: %d passed, %d failed ===\n", passed, failed);
    return failed > 0 ? 1 : 0;
}
