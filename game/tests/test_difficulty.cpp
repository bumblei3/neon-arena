// Tests for the opt-in difficulty levels (gameplay/difficulty.h).
#include "gameplay/difficulty.h"
#include <cstdio>
#include <cstring>

static int fails = 0, passes = 0;
#define TEST(name, cond) do { if (cond) { passes++; printf("  [PASS] %s\n", name); } \
    else { fails++; printf("  [FAIL] %s\n", name); } } while (0)

int main() {
    printf("\n[Difficulty]\n");
    const DifficultyScale e = difficultyScale(Difficulty::EASY);
    TEST("easy_changes_nothing", e.health == 1.0f && e.damage == 1.0f && e.count == 1.0f);
    const DifficultyScale n = difficultyScale(Difficulty::NORMAL), h = difficultyScale(Difficulty::HARD);
    TEST("normal_harder_than_easy", n.health > 1.0f && n.damage > 1.0f && n.count > 1.0f);
    TEST("hard_harder_than_normal", h.health > n.health && h.damage > n.damage && h.count > n.count);

    TEST("easy_bot_count_unchanged", scaledBotCount(7, Difficulty::EASY) == 7 && scaledBotCount(15, Difficulty::EASY) == 15);
    TEST("hard_more_bots", scaledBotCount(15, Difficulty::HARD) == 21);
    TEST("never_fewer_bots", scaledBotCount(1, Difficulty::NORMAL) >= 1 && scaledBotCount(0, Difficulty::HARD) == 0);

    TEST("step_right_wraps", stepDifficulty(Difficulty::HARD, +1) == Difficulty::EASY);
    TEST("step_left_wraps", stepDifficulty(Difficulty::EASY, -1) == Difficulty::HARD);
    TEST("from_int_rejects_junk", difficultyFromInt(7) == Difficulty::EASY && difficultyFromInt(-1) == Difficulty::EASY);
    TEST("from_int_keeps_valid", difficultyFromInt(2) == Difficulty::HARD);
    TEST("names_localized", strcmp(difficultyName(Difficulty::HARD, true), "SCHWER") == 0 &&
                            strcmp(difficultyName(Difficulty::EASY, false), "EASY") == 0);
    TEST("log_keys", strcmp(difficultyKey(Difficulty::NORMAL), "normal") == 0);

    printf("\n%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
