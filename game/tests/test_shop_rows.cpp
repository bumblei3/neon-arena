// Tests for the shop rows and point sinks (ui/shop_rows.h).
#include "ui/shop_rows.h"
#include "gameplay/stakes.h"
#include <cstdio>

static int fails = 0, passes = 0;
#define TEST(name, cond) do { if (cond) { passes++; printf("  [PASS] %s\n", name); } \
    else { fails++; printf("  [FAIL] %s\n", name); } } while (0)

int main() {
    printf("\n[Shop rows]\n");
    using namespace ShopRows;
    int rows[MAX_ROWS];
    TEST("all_rows", visible(true, true, true, rows) == 11 && rows[4] == 4 && rows[6] == HEAL && rows[9] == BONUS && rows[10] == DROP);
    const int n = visible(false, false, false, rows);
    TEST("no_offers_no_drop", n == 8 && rows[4] == HEAL && rows[5] == REROLL && rows[6] == STAKES && rows[7] == BONUS);
    TEST("down_from_speed_to_offer", move(3, 1, true, true, true) == 4);
    TEST("down_from_speed_without_offers_to_heal", move(3, 1, false, false, true) == HEAL);
    TEST("up_from_top_wraps_to_drop", move(0, -1, true, false, true) == DROP);
    TEST("up_from_top_wraps_to_bonus_without_drop", move(0, -1, true, false, false) == BONUS);
    TEST("down_from_last_wraps_to_top", move(DROP, 1, true, true, true) == 0);
    TEST("vanished_offer_restarts_at_top", move(5, 1, true, false, true) == 0);
    TEST("vanished_drop_restarts_at_top", move(DROP, 1, true, true, false) == 0);

    TEST("spec_row_after_speed", move(3, 1, true, true, true, true) == SPEC && move(SPEC, 1, true, true, true, true) == 4);
    TEST("master_row_after_spec", move(SPEC, 1, true, true, true, true, true) == MASTER && move(MASTER, 1, true, true, true, true, true) == 4 &&
                                  move(4, -1, true, true, true, true, true) == MASTER);
    TEST("all_rows_with_spec", visible(true, true, true, rows, true) == MAX_ROWS - 1 && visible(true, true, true, rows, true, true) == MAX_ROWS);

    printf("\n[Drop choice]\n");
    const bool some[5] = {false, true, false, true, false};
    const bool none[5] = {};
    TEST("drop_first_active", stepDrop(some, 5, -1, 0) == 1);
    TEST("drop_keeps_active_choice", stepDrop(some, 5, 3, 0) == 3);
    TEST("drop_moves_on_when_gone", stepDrop(some, 5, 2, 0) == 3 && stepDrop(some, 5, 4, 0) == 1);
    TEST("drop_steps_and_wraps", stepDrop(some, 5, 1, 1) == 3 && stepDrop(some, 5, 3, 1) == 1 &&
                                 stepDrop(some, 5, 1, -1) == 3);
    const bool one[5] = {false, false, true, false, false};
    TEST("drop_single_stays", stepDrop(one, 5, 2, 1) == 2 && stepDrop(one, 5, 2, -1) == 2);
    TEST("drop_none_active", stepDrop(none, 5, 2, 0) == -1 && stepDrop(none, 5, -1, 1) == -1);

    printf("\n[Point sinks]\n");
    TEST("heal_useless_at_full", !ShopRows::healUseful(100.0f, 100.0f));
    TEST("health_low_at_wave_clear_floor", ShopRows::healthLow(45.0f, 90.0f));
    TEST("health_not_low_above_half", !ShopRows::healthLow(60.0f, 100.0f));
    TEST("remind_heal_once", remindHeal(45.0f, 90.0f, 3, 0, false) && !remindHeal(45.0f, 90.0f, 3, 0, true));
    TEST("remind_heal_not_needed", !remindHeal(80.0f, 90.0f, 3, 0, false) && !remindHeal(45.0f, 90.0f, 0, 0, false) &&
                                   !remindHeal(45.0f, 90.0f, 3, HEAL, false));
    TEST("heal_useful_when_hurt", ShopRows::healUseful(60.0f, 100.0f));
    TEST("reroll_needs_more_than_two", !ShopRows::rerollUseful(2) && ShopRows::rerollUseful(3));
    TEST("sink_costs_one", ShopRows::SINK_COST == 1);

    printf("\n[Stakes]\n");
    TEST("stakes_none_changes_nothing", Stakes::healthScale(0) == 1.0f && Stakes::damageScale(0) == 1.0f &&
                                        Stakes::scoreScale(0) == 1.0f);
    TEST("stakes_cost_rises_by_one", Stakes::cost(0) == 2 && Stakes::cost(1) == 3 && Stakes::cost(20) == 22);
    TEST("stakes_needs_points", !Stakes::canBuy(1, 0, 0) && Stakes::canBuy(2, 0, 0) && !Stakes::canBuy(4, 3, 0));
    TEST("stakes_cap_per_wave", Stakes::canBuy(99, 2, 2) && !Stakes::canBuy(99, 3, 3));
    TEST("stakes_each_level_harder_and_richer", Stakes::healthScale(2) > Stakes::healthScale(1) &&
         Stakes::damageScale(2) > Stakes::damageScale(1) && Stakes::scoreScale(2) > Stakes::scoreScale(1));
    TEST("stakes_bad_save_value_is_none", Stakes::validLevel(-1) == 0 && Stakes::validLevel(4) == 0 &&
                                          Stakes::validLevel(3) == 3);

    printf("\n%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
