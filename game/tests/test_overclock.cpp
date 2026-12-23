// test_overclock.cpp - the Overclock rules (src/overclock_rules.h).
// (This file used to test its own copy of the upgrade table; the real
// table had no effect in the game and no way to buy it.)
#include <cstdio>
#include <cmath>
#include "../src/gameplay/overclock_rules.h"
#include "../src/gameplay/overclock_text.h"

using namespace OverclockRules;

static int passed = 0, failed = 0;
#define OC_TEST(name, cond) do { \
    if (cond) { printf("  [PASS] %s\n", name); passed++; } \
    else { printf("  [FAIL] %s\n", name); failed++; } } while (0)

int main() {
    printf("=== Overclock Rules Tests ===\n");

    // Loadout pools: Arena gets all, Ghost only what its kit can use.
    {
        int arena = 0, ghost = 0;
        for (int i = 0; i < COUNT; i++) {
            arena += availableFor(i, false);
            ghost += availableFor(i, true);
        }
        OC_TEST("arena_pool_all", arena == COUNT);
        OC_TEST("ghost_pool_five", ghost == 5);
        OC_TEST("ghost_no_plasma", !availableFor(PLASMA, true));
        OC_TEST("ghost_no_chain", !availableFor(CHAIN, true));
        OC_TEST("ghost_no_shield", !availableFor(SHIELD, true));
        OC_TEST("ghost_rail_is_sniper", availableFor(RAIL, true));
        OC_TEST("out_of_range", !availableFor(-1, false) && !availableFor(COUNT, false));
    }

    // Drawbacks leave 1 HP; the shop names the numbers of the level.
    {
        OC_TEST("drawback_full_when_healthy", drawbackDamage(80.0f, 15.0f) == 15.0f);
        OC_TEST("drawback_leaves_one_hp", drawbackDamage(15.0f, 15.0f) == 14.0f);
        OC_TEST("drawback_none_at_one_hp", drawbackDamage(1.0f, 15.0f) == 0.0f && drawbackDamage(0.4f, 5.0f) == 0.0f);
        OC_TEST("text_rail_1", bugText(RAIL, 1) == "miss -3 HP, next hit +3" && buffText(RAIL, 1) == "30% more rail/sniper damage");
        OC_TEST("rail_miss_levels", railMissDamageAt(0) == 0.0f && railMissDamageAt(1) == 3.0f &&
                                    railMissDamageAt(2) == 5.0f && railMissDamageAt(3) == 7.0f);
        OC_TEST("rail_miss_floor", railMissCost(90.0f, 100.0f, 7.0f) == 7.0f && railMissCost(28.0f, 100.0f, 7.0f) == 3.0f &&
                                   railMissCost(25.0f, 100.0f, 7.0f) == 0.0f && railMissCost(1.0f, 100.0f, 7.0f) == 0.0f);
        OC_TEST("miss_refund", railMissRefund(50.0f, 90.0f, 10.0f) == 10.0f && railMissRefund(85.0f, 90.0f, 10.0f) == 5.0f);
        OC_TEST("miss_refund_none", railMissRefund(50.0f, 90.0f, 0.0f) == 0.0f && railMissRefund(140.0f, 90.0f, 10.0f) == 0.0f);
        OC_TEST("text_rail_3", bugText(RAIL, 3) == "miss -7 HP, next hit +7" && buffText(RAIL, 3) == "120% more rail/sniper damage");
        OC_TEST("text_plasma", bugText(PLASMA, 1) == "6s of fire locks it for 1s" && bugText(PLASMA, 3) == "4s of fire locks it for 3s");
        OC_TEST("text_german", buffText(RAIL, 3, true) == "120% mehr Rail-/Sniper-Schaden" && buffText(CHAIN, 1, true) == "Blitz springt auf 1 Bot mehr" &&
                                   nameText(BLAST, "x", true) == "Kettenreaktion" && nameText(BLAST, "x", false) == "x" && bugNameText(PHASE, "x", true) == "Phasensperre");
        OC_TEST("text_backlash_2", bugText(CHAIN, 2) == "6 HP every 2s on target");
        OC_TEST("text_risky_2", buffText(RISKY, 2) == "2.25x score" && bugText(RISKY, 2) == "lose 10 score per second");
        bool all = true;
        for (int i = 0; i < COUNT; i++)
            for (int lv = 1; lv <= 3; lv++) all = all && !buffText(i, lv).empty() && !bugText(i, lv).empty();
        OC_TEST("text_for_every_overclock", all);
    }

    // Offers: two distinct eligible ones, -1 when the pool runs dry.
    {
        bool all[COUNT];
        for (int i = 0; i < COUNT; i++) all[i] = true;
        bool distinct = true, inPool = true;
        for (int r1 = 0; r1 < 40; r1++)
            for (int r2 = 0; r2 < 40; r2++) {
                int o[2];
                rollOffers(all, r1, r2, o);
                if (o[0] == o[1]) distinct = false;
                if (o[0] < 0 || o[0] >= COUNT || o[1] < 0 || o[1] >= COUNT) inPool = false;
            }
        OC_TEST("offers_distinct", distinct);
        OC_TEST("offers_valid", inPool);

        bool seen[COUNT] = {};
        for (int r1 = 0; r1 < COUNT; r1++)
            for (int r2 = 0; r2 < COUNT; r2++) {
                int o[2];
                rollOffers(all, r1, r2, o);
                seen[o[0]] = seen[o[1]] = true;
            }
        bool every = true;
        for (int i = 0; i < COUNT; i++) every = every && seen[i];
        OC_TEST("offers_reach_every_overclock", every);

        bool two[COUNT] = {};
        two[PHASE] = two[RAIL] = true;
        bool onlyEligible = true;
        for (int r = 0; r < 20; r++) {
            int o[2];
            rollOffers(two, r, r * 7, o);
            for (int k = 0; k < 2; k++)
                if (o[k] != PHASE && o[k] != RAIL) onlyEligible = false;
        }
        OC_TEST("offers_only_eligible", onlyEligible);

        bool one[COUNT] = {};
        one[BLAST] = true;
        int o[2];
        rollOffers(one, 5, 9, o);
        OC_TEST("one_left_one_offer", o[0] == BLAST && o[1] == -1);

        bool none[COUNT] = {};
        rollOffers(none, 3, 4, o);
        OC_TEST("none_left_no_offer", o[0] == -1 && o[1] == -1);
    }

    // Plasma heat: a burst of 8 shots overheats and resets the heat;
    // steady fire at level 1 (0.425 s) overheats after about 6 s; slow
    // fire never does.
    {
        float heat = 0.0f;
        int overheatAt = -1;
        for (int shot = 1; shot <= 8; shot++)
            if (plasmaShotOverheats(heat) && overheatAt < 0) overheatAt = shot;
        OC_TEST("burst_overheats_on_8th", overheatAt == 8);
        OC_TEST("overheat_resets_heat", heat == 0.0f);
        heat = 0.0f;
        float t = 0.0f, hitAt = -1.0f;
        for (int shot = 0; shot < 100 && hitAt < 0.0f; shot++) {
            if (plasmaShotOverheats(heat)) hitAt = t;
            heat = plasmaHeatCool(heat, 0.425f);
            t += 0.425f;
        }
        OC_TEST("steady_fire_overheats_5_to_7s", hitAt > 5.0f && hitAt < 7.0f);
        heat = 0.0f;
        bool slowOverheats = false;
        for (int shot = 0; shot < 100; shot++) {
            slowOverheats = slowOverheats || plasmaShotOverheats(heat);
            heat = plasmaHeatCool(heat, 1.0f);
        }
        OC_TEST("one_shot_a_second_never", !slowOverheats);
        OC_TEST("heat_floor_zero", plasmaHeatCool(0.5f, 10.0f) == 0.0f);
    }

    // Backlash: rate per second spread over 20 beams a second.
    OC_TEST("backlash_per_beam", std::fabs(backlashChancePerBeam(BACKLASH_RATE, 0.05f) - 0.0125f) < 1e-6f);
    OC_TEST("backlash_capped", backlashChancePerBeam(100.0f, 0.05f) == 1.0f);

    // Score leak: fractional points carry over frames (the old cast to
    // int took nothing at 60 fps).
    {
        float carry = 0.0f;
        int total = 0;
        for (int f = 0; f < 600; f++) total += scoreLeak(SCORE_LEAK, 1.0f / 60.0f, carry);
        OC_TEST("leak_5_per_second", total >= 49 && total <= 50);
        carry = 0.0f;
        OC_TEST("no_leak_without_bug", scoreLeak(0.0f, 1.0f, carry) == 0);
    }

    // Numbers the shop texts promise.
    OC_TEST("rail_x1_3", std::fabs(RAIL_DAMAGE_STEP - 1.3f) < 1e-6f);
    OC_TEST("phase_half_second", std::fabs(PHASE_TIME - 0.5f) < 1e-6f);
    OC_TEST("blast_25", BLAST_DAMAGE == 25.0f);

    // Offers for weapons the run does not use are rarer.
    {
        const int lightning[4] = {0, 200, 2, 0}, early[4] = {0, 10, 0, 0}, both[4] = {5, 200, 5, 0}, sniper[4] = {0, 0, 0, 40};
        const auto pool = [](const int shots[4], bool ghost, int roll, int allowed = COUNT) {
            bool e[COUNT];
            int rolls[COUNT];
            for (int i = 0; i < COUNT; i++) { e[i] = i < allowed; rolls[i] = roll; }
            preferUsedWeapons(e, ghost, shots, rolls);
            int mask = 0;
            for (int i = 0; i < COUNT; i++) mask |= e[i] << i;
            return mask;
        };
        const int all = (1 << COUNT) - 1;
        OC_TEST("unused_weapons_leave_pool", pool(lightning, false, 1) == (all & ~(1 << PLASMA) & ~(1 << RAIL)));
        OC_TEST("unused_weapons_stay_sometimes", pool(lightning, false, OFFER_UNUSED_ONE_IN) == all);
        OC_TEST("used_weapons_stay", pool(both, false, 1) == all);
        OC_TEST("not_before_the_run_is_known", pool(early, false, 1) == all);
        OC_TEST("ghost_sniper_keeps_rail", (pool(sniper, true, 1) & (1 << RAIL)) != 0);
        int left = 0;
        for (int m = pool(lightning, false, 1, 3); m; m >>= 1) left += m & 1;
        OC_TEST("two_offers_remain", left >= 2);
    }

    // Shop line for an offer whose weapon has not fired this run.
    {
        const int none[4] = {0, 0, 0, 0}, railOnly[4] = {12, 0, 0, 0}, sniper[4] = {0, 0, 0, 5};
        OC_TEST("unused_plasma", unusedWeaponText(PLASMA, false, railOnly, false) == "ONLY FOR THE PLASMA RIFLE, NOT FIRED THIS RUN");
        OC_TEST("unused_chain_de", unusedWeaponText(CHAIN, false, none, true) == "NUR FÜR DEN BLITZ, IN DIESEM RUN NOCH NICHT BENUTZT");
        OC_TEST("used_rail_silent", unusedWeaponText(RAIL, false, railOnly, false).empty());
        OC_TEST("ghost_rail_is_sniper", unusedWeaponText(RAIL, true, sniper, false).empty() &&
                                            unusedWeaponText(RAIL, true, railOnly, false) == "ONLY FOR THE SNIPER, NOT FIRED THIS RUN");
        OC_TEST("not_a_weapon_silent", unusedWeaponText(PHASE, false, none, false).empty() && weaponOf(SHIELD, false) == -1);
    }

    printf("\n=== Results: %d passed, %d failed ===\n", passed, failed);
    return failed ? 1 : 0;
}
