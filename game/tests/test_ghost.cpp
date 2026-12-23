#include <cstdio>
#include <cmath>
#include "../src/gameplay/ghost_rules.h"
#include "../src/core/config.h"
#include "../src/core/game_math.h"

static int passed = 0, failed = 0;

#define T(name, expr) do { \
    printf("  Running %s... ", name); \
    fflush(stdout); \
    if (expr) { printf("PASSED\n"); passed++; } \
    else { printf("FAILED\n"); failed++; } \
} while (0)

int main() {
    printf("\n[Stealth Bots]\n");
    T("stealth_hidden_from_ghost_until_marked",
        GhostRules::stealthHidden(true, 5, false) && !GhostRules::stealthHidden(true, 5, true));
    T("stealth_not_hidden_in_arena", !GhostRules::stealthHidden(false, 5, false));
    T("other_bots_never_hidden", !GhostRules::stealthHidden(true, 0, false));
    T("stealth_hint_only_with_one_and_three_times",
        !GhostRules::stealthHintDue(false, 0) && GhostRules::stealthHintDue(true, 0) &&
        GhostRules::stealthHintDue(true, 2) && !GhostRules::stealthHintDue(true, 3));

    printf("\n[Ghost Energy]\n");
    T("cannot_spend_on_cooldown",
        !GhostRules::canActivate(100.0f, GhostRules::SCANNER_COST, 1.0f));
    T("cannot_spend_if_poor",
        !GhostRules::canActivate(10.0f, GhostRules::SCANNER_COST, 0.0f));
    T("can_spend_when_ready",
        GhostRules::canActivate(40.0f, GhostRules::SCANNER_COST, 0.0f));
    T("spend_does_not_go_negative",
        GhostRules::spendEnergy(25.0f, GhostRules::SCANNER_COST) == 0.0f);
    T("energy_clamped_to_max",
        GhostRules::addEnergy(90.0f, 50.0f) == GhostRules::ENERGY_MAX);
    T("start_energy_can_cloak_or_scan",
        GhostRules::ENERGY_START >= GhostRules::SCANNER_COST &&
        GhostRules::ENERGY_START >= GhostRules::CLOAK_COST);

    printf("\n[Ghost Sniper]\n");
    T("miss_lockout_is_1_5s", GhostRules::sniperLockout(false, false) == 1.5f);
    T("hit_lockout_shorter", GhostRules::sniperLockout(true, false) == 1.5f);
    T("kill_lockout_shortest", GhostRules::sniperLockout(true, true) == 0.8f);
    T("ambush_doubles_damage",
        GhostRules::sniperDamage(true) == GhostRules::SNIPER_DAMAGE * 2.0f);
    T("hip_damage_is_200", GhostRules::sniperDamage(false) == 200.0f);
    T("sniper_level_adds_30", GhostRules::sniperDamage(false, 2) == 230.0f &&
                              GhostRules::sniperDamage(false, 5) == 320.0f);
    T("ambush_doubles_leveled_damage", GhostRules::sniperDamage(true, 3) == 2.0f * 260.0f);
    T("marked_radius_wider",
        GhostRules::sniperHitRadius(true) > GhostRules::sniperHitRadius(false));
    T("stealth_kill_pays_more",
        GhostRules::energyFromKill(true) > GhostRules::energyFromKill(false));

    printf("\n[Ghost Combo]\n");
    T("combo_zero_or_one_no_bonus",
        GhostRules::comboDamageMultiplier(0) == 1.0f &&
        GhostRules::comboDamageMultiplier(1) == 1.0f);
    T("combo_two_steps_25pct",
        GhostRules::comboDamageMultiplier(2) == 1.25f);
    T("combo_five_doubles_damage",
        GhostRules::comboDamageMultiplier(5) == 2.0f);
    T("combo_capped_at_max_level",
        GhostRules::comboDamageMultiplier(9) == 2.0f);
    T("combo_negative_no_penalty",
        GhostRules::comboDamageMultiplier(-3) == 1.0f);

    printf("\n[Hitscan]\n");
    {
        float t = -1.0f;
        bool hit = GhostRules::rayHitsSphere(
            0, 1, 0,  0, 0, -1,
            0, 1, -10,  0.85f, 120.0f, &t);
        T("ray_hits_bot_ahead", hit && t > 9.0f && t < 11.0f);
    }
    {
        bool hit = GhostRules::rayHitsSphere(
            0, 1, 0,  0, 0, -1,
            8, 1, -10,  0.85f, 120.0f, nullptr);
        T("ray_misses_offset_bot", !hit);
    }
    {
        bool hit = GhostRules::rayHitsSphere(
            0, 1, 0,  0, 0, -1,
            1.2f, 1, -10,  1.35f, 120.0f, nullptr);
        T("marked_radius_catches_near_miss", hit);
    }
    {
        bool hit = GhostRules::rayHitsSphere(
            0, 1, 0,  0, 0, -1,
            0, 1, 10,  0.85f, 120.0f, nullptr);
        T("ray_ignores_behind", !hit);
    }

    printf("\n[Cloak]\n");
    {
        auto hunt = GhostRules::huntPosition(true, 10, 20, 1, 2);
        T("cloaked_hunts_last_known", hunt.x == 1.0f && hunt.z == 2.0f);
    }
    {
        auto hunt = GhostRules::huntPosition(false, 10, 20, 1, 2);
        T("visible_hunts_player", hunt.x == 10.0f && hunt.z == 20.0f);
    }
    T("proximity_2m_breaks", GhostRules::cloakBreaksOnProximity(1.9f));
    T("proximity_far_holds", !GhostRules::cloakBreaksOnProximity(2.5f));

    printf("\n[Tac Nuke]\n");
    T("nuke_costs_more_than_start_energy",
        GhostRules::NUKE_COST > GhostRules::ENERGY_START);
    T("cannot_nuke_at_start",
        !GhostRules::canActivate(GhostRules::ENERGY_START, GhostRules::NUKE_COST, 0.0f));
    T("can_nuke_at_80",
        GhostRules::canActivate(80.0f, GhostRules::NUKE_COST, 0.0f));
    T("boss_survives_one_nuke",
        GhostRules::nukeDamageFor(true) < 750.0f);
    T("trash_dies_to_nuke",
        GhostRules::nukeDamageFor(false) >= 1000.0f);
    // Arena Nuclear Blast: same boss hit as the tac-nuke; a wave-5 boss
    // ((750 + 55*5) * 1.3 = 1332 HP) survives it, drones do not.
    T("arena_nuke_boss_hit_as_tac_nuke",
        nuclearBlastDamageFor(true) == GhostRules::NUKE_BOSS_DAMAGE);
    T("arena_nuke_boss_survives",
        nuclearBlastDamageFor(true) < (750.0f + 55.0f * 5.0f) * 1.3f);
    T("arena_nuke_kills_drones",
        nuclearBlastDamageFor(false) >= 10000.0f);
    T("point_in_radius",
        GhostRules::inNukeRadius(0, 0, 0, 0));
    T("point_outside_radius",
        !GhostRules::inNukeRadius(20, 0, 0, 0));
    {
        float gx = 0, gz = 0;
        GhostRules::groundAim(0, 1.7f, 0,  0, -1, -1,  50.0f, 40.0f, &gx, &gz);
        T("ground_aim_hits_plane", fabsf(gz) > 0.5f);
    }
    {
        auto evade = GhostRules::evadeTarget(0, 0, 10, 0, 20);
        T("evade_runs_away_from_nuke", evade.x < 0.0f);
    }

    printf("\n[Detector]\n");
    {
        // Facing +X (yaw = pi/2), player in front
        float yaw = 1.570796f;
        T("detector_sees_ahead",
            GhostRules::inDetectorCone(0, 0, yaw, 8, 0));
        T("detector_misses_behind",
            !GhostRules::inDetectorCone(0, 0, yaw, -8, 0));
        T("detector_misses_far",
            !GhostRules::inDetectorCone(0, 0, yaw, 20, 0));
        T("detector_misses_side",
            !GhostRules::inDetectorCone(0, 0, yaw, 0, 8));
    }

    // The sniper must hit what is drawn. Eye 1.7 above flat ground, a
    // bot 10 ahead standing on it (pos.y = groundY + hover 0). Aiming at
    // the drawn chest, stomach or head hits the sphere at the body's
    // middle; the old sphere at pos (the feet) missed chest and head.
    {
        printf("\n[Sniper Hits The Drawn Body]\n");
        const float eyeY = 1.7f, groundY = 0.0f, posY = 0.0f, dist = 10.0f;
        const float cy = botModelCenterY(posY, groundY, 0);
        const float r = GhostRules::SNIPER_HIT_RADIUS * BOT_HIT_RADIUS_SCALE;
        auto rayHits = [&](float aimY, float centerY, float rad) {
            float dy = aimY - eyeY, len = std::sqrt(dist * dist + dy * dy);
            return GhostRules::rayHitsSphere(0, eyeY, 0, 0, dy / len, -dist / len,
                                             0, centerY, -dist, rad, GhostRules::SNIPER_RANGE);
        };
        auto hitsAt = [&](float aimY) {  // capsule, as fireGhost tests it
            return rayHits(aimY, cy - BOT_HIT_HALF_HEIGHT, r) || rayHits(aimY, cy + BOT_HIT_HALF_HEIGHT, r);
        };
        // Drawn model at hover 0: feet ~-0.25, top ~1.9 (origin formula).
        T("body_center_mid_model", cy > 0.7f && cy < 1.0f);
        T("chest_hits", hitsAt(1.3f));
        T("stomach_hits", hitsAt(0.8f));
        T("head_hits", hitsAt(1.75f));
        T("legs_hit", hitsAt(0.1f));
        T("above_head_misses", !hitsAt(2.6f));
        T("old_feet_sphere_missed_chest",
          !rayHits(1.3f, posY, GhostRules::SNIPER_HIT_RADIUS) &&
          !rayHits(1.75f, posY, GhostRules::SNIPER_HIT_RADIUS));
        T("boss_center_scales", botModelCenterY(0, 0, 4) > 2.0f * cy);
    }

    printf("\n=== Ghost tests: %d passed, %d failed ===\n", passed, failed);
    return failed ? 1 : 0;
}
