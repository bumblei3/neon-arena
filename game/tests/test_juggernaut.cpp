// test_juggernaut.cpp - Juggernaut boss state machine and boss rotation
#include "../src/ai/juggernaut.h"
#include <cstdio>
#include <string>
#include <cmath>

static int fails = 0;
#define TEST(name, cond) do { if (cond) printf("  PASS %s\n", name); else { printf("  FAIL %s\n", name); fails++; } } while (0)

using namespace Juggernaut;

// Runs the machine with the player standing still until `phase` is reached
// (or `maxT` seconds pass). The boss does not move unless `follow`.
static float runUntil(State& s, Phase phase, float px, float pz, float& bx, float& bz,
                      bool follow, float maxT, bool* hit = nullptr) {
    const float dt = 1.0f / 120.0f;
    float t = 0.0f;
    while (s.phase != phase && t < maxT) {
        Step st = update(s, dt, bx, bz, px, pz, false);
        if (hit && st.hitPlayer) *hit = true;
        if (follow && st.overrideMove) { bx += st.vx * dt; bz += st.vz * dt; }
        t += dt;
    }
    return t;
}

int main() {
    printf("\n[Juggernaut]\n");
    TEST("rotation_w5_warden", bossKindForWave(5) == BossKind::WARDEN);
    TEST("rotation_w10_jugg", bossKindForWave(10) == BossKind::JUGGERNAUT);
    TEST("rotation_w15_hive", bossKindForWave(15) == BossKind::HIVE);
    TEST("rotation_w20_warden", bossKindForWave(20) == BossKind::WARDEN);
    TEST("rotation_w25_jugg", bossKindForWave(25) == BossKind::JUGGERNAUT);
    TEST("rotation_w30_hive", bossKindForWave(30) == BossKind::HIVE);
    TEST("rotation_nonboss_safe", (int)bossKindForWave(0) >= 0 && (int)bossKindForWave(0) <= 2);
    TEST("hive_name", std::string(bossKindName(BossKind::HIVE)) == "HIVE");
    TEST("names", std::string(bossKindName(BossKind::JUGGERNAUT)) == "JUGGERNAUT");

    {   // Stalks first, then winds up toward the player.
        State s; float bx = 0, bz = 0;
        float t = runUntil(s, Phase::WINDUP, 0, 15, bx, bz, false, 10);
        TEST("first_windup_after_delay", std::fabs(t - kFirstCharge) < 0.05f);
        TEST("windup_aims_at_player", std::fabs(s.dirX) < 1e-3f && std::fabs(s.dirZ - 1.0f) < 1e-3f);
    }
    {   // Too close or too far: no wind-up.
        State s; float bx = 0, bz = 0;
        runUntil(s, Phase::WINDUP, 0, 3, bx, bz, false, 6);
        TEST("no_windup_point_blank", s.phase == Phase::STALK);
        State s2;
        runUntil(s2, Phase::WINDUP, 0, 60, bx, bz, false, 6);
        TEST("no_windup_far", s2.phase == Phase::STALK);
    }
    {   // The aim locks in the last part of the wind-up: a side-step dodges.
        State s; float bx = 0, bz = 0;
        runUntil(s, Phase::WINDUP, 0, 15, bx, bz, false, 10);
        const float dt = 1.0f / 120.0f;
        for (float t = 0; t < kWindup - kAimLock + 0.05f; t += dt) update(s, dt, bx, bz, 0, 15, false);
        const float dx = s.dirX, dz = s.dirZ;
        update(s, dt, bx, bz, 6, 15, false);  // player sidesteps
        TEST("aim_locked_late", std::fabs(s.dirX - dx) < 1e-5f && std::fabs(s.dirZ - dz) < 1e-5f);
        bool hit = false;
        runUntil(s, Phase::STUNNED, 6, 15, bx, bz, true, 5, &hit);
        TEST("sidestep_dodges", !hit);
        TEST("charge_ends_stunned", s.phase == Phase::STUNNED);
        TEST("stunned_double_damage", damageTakenScale(s) == kStunDamageScale);
        TEST("charge_distance_capped", std::sqrt(bx * bx + bz * bz) <= kChargeMaxDist + 0.5f);
    }
    {   // Standing still in the lane gets hit exactly once.
        State s; float bx = 0, bz = 0;
        runUntil(s, Phase::CHARGE, 0, 15, bx, bz, false, 10);
        int hits = 0;
        const float dt = 1.0f / 120.0f;
        for (int i = 0; i < 600 && s.phase == Phase::CHARGE; i++) {
            Step st = update(s, dt, bx, bz, 0, 15, false);
            if (st.hitPlayer) hits++;
            bx += st.vx * dt; bz += st.vz * dt;
        }
        TEST("hit_once", hits == 1);
    }
    {   // A wall stops the charge at once; the stun wears off back to stalking.
        State s; float bx = 0, bz = 0;
        runUntil(s, Phase::CHARGE, 0, 15, bx, bz, false, 10);
        Step st = update(s, 0.01f, bx, bz, 0, 15, true);
        TEST("wall_stuns", s.phase == Phase::STUNNED && st.stunStarted && st.vx == 0 && st.vz == 0);
        float t = runUntil(s, Phase::STALK, 0, 15, bx, bz, false, 10);
        TEST("stun_duration", std::fabs(t - kStun) < 0.05f);
        TEST("normal_damage_after", damageTakenScale(s) == 1.0f);
        TEST("later_stalk_longer", s.stalkFor == kStalkTime);
    }
    {   // Not stunned: normal damage. Charge outruns the player.
        State s;
        TEST("normal_damage_stalk", damageTakenScale(s) == 1.0f);
        TEST("charge_faster_than_player", kChargeSpeed > 2.0f * 10.0f);
        TEST("windup_readable", kWindup >= 1.0f && kAimLock < kWindup * 0.5f);
    }

    printf("\n%s (%d failures)\n", fails ? "SOME TESTS FAILED" : "ALL PASSED", fails);
    return fails ? 1 : 0;
}
