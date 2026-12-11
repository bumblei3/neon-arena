// test_hive.cpp - Hive boss: distance keeping, summon timing, drone cap
#include "../src/ai/hive.h"
#include <cstdio>
#include <cmath>

static int fails = 0;
#define TEST(name, cond) do { if (cond) printf("  PASS %s\n", name); else { printf("  FAIL %s\n", name); fails++; } } while (0)

using namespace Hive;
static const float dt = 1.0f / 120.0f;

// Runs until drones come out; returns the time and the count.
static float untilSummon(State& s, int alive, int cap, int& got, float maxT = 30.0f) {
    float t = 0.0f;
    got = 0;
    while (t < maxT) {
        Step st = update(s, dt, 0, 20, 0, 0, alive, cap);
        t += dt;
        if (st.summon > 0) { got = st.summon; break; }
    }
    return t;
}

int main() {
    printf("\n[Hive]\n");
    {
        State s; int got;
        float t = untilSummon(s, 0, kMaxDrones, got);
        TEST("first_summon_time", std::fabs(t - (kFirstSummon + kTell)) < 0.05f);
        TEST("summons_pair", got == kDronesPerSummon);
        t = untilSummon(s, 2, kMaxDrones, got);
        TEST("next_summon_time", std::fabs(t - (kSummonEvery + kTell)) < 0.05f);
        TEST("fills_to_cap", got == (kMaxDrones - 2 < kDronesPerSummon ? kMaxDrones - 2 : kDronesPerSummon));
    }
    {   // At the cap it does not pulse; one slot free: one drone.
        State s; int got;
        untilSummon(s, kMaxDrones, kMaxDrones, got, 20.0f);
        TEST("no_summon_at_cap", got == 0 && !s.telling);
        untilSummon(s, kMaxDrones - 1, kMaxDrones, got);
        TEST("one_slot_one_drone", got == 1);
    }
    {   // Tell is announced and visible before the drones.
        State s;
        bool told = false; float t = 0;
        while (t < 10.0f) {
            Step st = update(s, dt, 0, 20, 0, 0, 0, kMaxDrones);
            t += dt;
            if (st.tellStarted) told = true;
            if (st.summon) break;
        }
        TEST("tell_before_summon", told);
        State s2; s2.started = true; s2.telling = true; s2.tellT = kTell * 0.5f;
        TEST("tell_progress", std::fabs(tellProgress(s2) - 0.5f) < 1e-4f);
        TEST("no_tell_progress", tellProgress(State()) < 0.0f);
    }
    {   // Distance band: too close backs off, too far closes in, in band circles.
        State s;
        Step near = update(s, dt, 0, 5, 0, 0, 0, 4);
        TEST("backs_off_when_near", near.vz > 0.0f);
        Step far = update(s, dt, 0, 50, 0, 0, 0, 4);
        TEST("closes_in_when_far", far.vz < 0.0f);
        Step mid = update(s, dt, 0, (kNear + kFar) * 0.5f, 0, 0, 0, 4);
        TEST("circles_in_band", std::fabs(mid.vz) < 1e-4f && std::fabs(mid.vx) > 1.0f);
        TEST("speed_capped", std::sqrt(near.vx * near.vx + near.vz * near.vz) <= kSpeed + 1e-3f);
    }
    {   // Simulated: following its own steps it stays in the band.
        State s; float hx = 0, hz = 6; bool ok = true;
        for (int i = 0; i < 120 * 20; i++) {
            Step st = update(s, dt, hx, hz, 0, 0, 4, 4);
            hx += st.vx * dt; hz += st.vz * dt;
            const float d = std::sqrt(hx * hx + hz * hz);
            if (i > 120 * 5 && (d < kNear - 1.0f || d > kFar + 1.0f)) ok = false;
        }
        TEST("stays_in_band", ok);
    }
    {   // The brood runs out: 6 drones in all, then no more pulses.
        State s; int got, total = 0;
        for (int i = 0; i < 10; i++) { untilSummon(s, 0, kMaxDrones, got); total += got; }
        TEST("brood_total", total == kBrood);
        TEST("brood_spent", spent(s) && !s.telling);
    }
    TEST("drones_fragile", kDroneHealthScale <= 0.5f);
    TEST("drones_weak", kDroneDamageScale <= 0.5f);
    TEST("cap_small", kMaxDrones <= 4);

    printf("\n%s (%d failures)\n", fails ? "SOME TESTS FAILED" : "ALL PASSED", fails);
    return fails ? 1 : 0;
}
