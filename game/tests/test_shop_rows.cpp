// Tests for the shop rows and point sinks (ui/shop_rows.h).
#include "ui/shop_rows.h"
#include <cstdio>

static int fails = 0, passes = 0;
#define TEST(name, cond) do { if (cond) { passes++; printf("  [PASS] %s\n", name); } \
    else { fails++; printf("  [FAIL] %s\n", name); } } while (0)

int main() {
    printf("\n[Shop rows]\n");
    int rows[8];
    TEST("all_rows", ShopRows::visible(true, true, rows) == 8 && rows[4] == 4 && rows[7] == ShopRows::REROLL);
    const int n = ShopRows::visible(false, false, rows);
    TEST("no_offers_skips_4_5", n == 6 && rows[4] == ShopRows::HEAL && rows[5] == ShopRows::REROLL);
    TEST("down_from_speed_to_offer", ShopRows::move(3, 1, true, true) == 4);
    TEST("down_from_speed_without_offers_to_heal", ShopRows::move(3, 1, false, false) == ShopRows::HEAL);
    TEST("up_from_top_wraps_to_reroll", ShopRows::move(0, -1, true, false) == ShopRows::REROLL);
    TEST("down_from_reroll_wraps_to_top", ShopRows::move(ShopRows::REROLL, 1, true, true) == 0);
    TEST("vanished_offer_restarts_at_top", ShopRows::move(5, 1, true, false) == 0);

    printf("\n[Point sinks]\n");
    TEST("heal_useless_at_full", !ShopRows::healUseful(100.0f, 100.0f));
    TEST("heal_useful_when_hurt", ShopRows::healUseful(60.0f, 100.0f));
    TEST("reroll_needs_more_than_two", !ShopRows::rerollUseful(2) && ShopRows::rerollUseful(3));
    TEST("sink_costs_one", ShopRows::SINK_COST == 1);

    printf("\n%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
