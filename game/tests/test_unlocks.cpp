// test_unlocks.cpp - which overclocks the shop may offer (src/unlocks.h).
#include <cstdio>
#include "../src/gameplay/unlocks.h"

using namespace OverclockRules;
using AS = AchievementSystem;

static int failed = 0, passed = 0;
#define T(name, cond) do { if (cond) { printf("  [PASS] %s\n", name); passed++; } \
                           else { printf("  [FAIL] %s\n", name); failed++; } } while (0)

int main() {
    printf("=== Unlocks Tests ===\n");
    AS::AchievementProgress fresh;
    T("start_three_open", Unlocks::unlockedMask(fresh) == ((1u << RAIL) | (1u << ADRENALINE) | (1u << RISKY)));
    int ghostOpen = 0;
    for (int i = 0; i < COUNT; i++) ghostOpen += availableFor(i, true) && Unlocks::isUnlocked(i, fresh);
    T("ghost_has_offers_at_start", ghostOpen >= 2);

    // Every locked overclock opens with its own achievement, and the
    // achievement leads back to it.
    bool distinct = true, inverse = true;
    for (int i = 0; i < COUNT; i++) {
        const int a = Unlocks::unlockAchievement(i);
        if (a < 0) continue;
        for (int j = i + 1; j < COUNT; j++)
            if (Unlocks::unlockAchievement(j) == a) distinct = false;
        if (Unlocks::overclockFor((AS::ID)a) != i) inverse = false;
    }
    T("one_achievement_each", distinct);
    T("overclockFor_inverse", inverse);
    T("first_blood_opens_nothing", Unlocks::overclockFor(AS::ID::FIRST_BLOOD) == -1);

    // Clearing wave 5 (the first boss) opens Chain Reaction, nothing else.
    AS::AchievementProgress p;
    AS::WaveEvent w;
    w.wave = 5;
    AS::recordWaveClear(p, w);
    const unsigned m = Unlocks::unlockedMask(p);
    T("wave5_opens_chain_reaction", (m & (1u << BLAST)) && !(m & (1u << PLASMA)) && !(m & (1u << PHASE)));

    // 100 lifetime kills open Phase Shift; three in a second Lightning Chain+.
    for (int k = 0; k < 99; k++) AS::recordKill(p, AS::KillEvent());
    T("99_kills_phase_locked", !Unlocks::isUnlocked(PHASE, p));
    AS::KillEvent burst;
    burst.killsInLastSecond = 3;
    AS::recordKill(p, burst);
    T("100_kills_phase_open", Unlocks::isUnlocked(PHASE, p));
    T("multikill_opens_chain_plus", Unlocks::isUnlocked(CHAIN, p));

    // Everything opens eventually.
    AS::AchievementProgress all;
    for (int a = 0; a < (int)AS::ID::COUNT; a++) all.unlock((AS::ID)a);
    T("all_open", Unlocks::unlockedMask(all) == (1u << COUNT) - 1);

    printf("\n=== Results: %d passed, %d failed ===\n", passed, failed);
    return failed ? 1 : 0;
}
