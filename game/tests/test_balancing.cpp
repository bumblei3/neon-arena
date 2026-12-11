#include <cassert>
#include <cmath>
#include <cstdio>
#include "../src/gameplay/balancing.h"

int main() {
    const BalancingDB& db = BalancingDB::get();
    auto r = db.analyze();
    assert(r.totalDpsP1 > 0);
    assert(r.totalDpsP10 >= r.totalDpsP1);
    assert(r.timeToKillW1 > 0);
    assert(r.survivalScoreW10 > 0);
    assert(r.recommendedBotCap > 0);
    printf("[PASS] balancing_analyze_sane\n");
    // Shared runtime/sim HP curve: 6%/wave, 4.0x at wave 50.
    assert(std::abs(botHealthMultiplier(20) - 2.2f) < 1e-5f);
    assert(std::abs(botHealthMultiplier(50) - 4.0f) < 1e-5f);
    printf("[PASS] balancing_bot_health_curve_6pct\n");
    // weapon lookup
    assert(db.getWeapon("Railgun") != nullptr);
    assert(db.getWeapon("Nonexistent") == nullptr);
    printf("[PASS] balancing_weapon_lookup\n");
    // wave difficulty monotonic-ish
    float d1 = db.getDifficulty(1);
    float d10 = db.getDifficulty(10);
    assert(d10 >= d1);
    printf("[PASS] balancing_difficulty_monotonic\n");
    // First attack after a spawn: 0.5-1.5 s, clamped (no volley on spawn).
    assert(std::abs(firstAttackDelay(0.0f) - 0.5f) < 1e-6f);
    assert(std::abs(firstAttackDelay(1.0f) - 1.5f) < 1e-6f);
    assert(std::abs(firstAttackDelay(-3.0f) - 0.5f) < 1e-6f && std::abs(firstAttackDelay(7.0f) - 1.5f) < 1e-6f);
    for (int i = 0; i < 200; i++) {
        const float d = randomFirstAttackDelay();
        assert(d >= 0.5f && d <= 1.5f);
    }
    printf("[PASS] balancing_first_attack_delay\n");
    printf("=== Balancing Tests: 5 passed, 0 failed ===\n");
    return 0;
}
