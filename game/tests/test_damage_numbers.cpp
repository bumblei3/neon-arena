// Tests for the numbers over hit bots (gameplay/damage_numbers.h).
#include "gameplay/damage_numbers.h"
#include <cstdio>

static int fails = 0, passes = 0;
#define TEST(name, cond) do { if (cond) { passes++; printf("  [PASS] %s\n", name); } \
    else { fails++; printf("  [FAIL] %s\n", name); } } while (0)

int main() {
    using namespace DamageNumbers;
    std::vector<Number> list;
    int next = 0, a = 0, b = 0;

    printf("\n[Adding up]\n");
    for (int i = 0; i < 20; i++) {  // the beam on one bot for a second
        add(list, next, a, Vec3(0, 2, 0), 1.6f, false);
        update(list, 0.05f);
    }
    TEST("beam_is_one_number", list.size() == 1 && std::fabs(list[0].amount - 32.0f) < 0.01f && text(list[0].amount) == "32");
    add(list, next, b, Vec3(0.2f, 2, 0), 5.0f, false);
    TEST("bot_next_to_it_has_its_own", list.size() == 2 && list[1].amount == 5.0f);
    for (int i = 0; i < 6; i++) update(list, 0.05f);  // railgun pace
    add(list, next, a, Vec3(0, 2, 0), 50.0f, false);
    TEST("slow_hits_are_separate", list.size() == 3 && list[2].amount == 50.0f);
    TEST("old_one_rises", list[0].pos.y > 2.0f && list[2].pos.y == 2.0f);
    add(list, next, a, Vec3(0, 2, 0), 10.0f, true);
    TEST("kill_marks_the_sum", list.size() == 3 && list[2].kill && list[2].amount == 60.0f);
    for (int i = 0; i < 20; i++) update(list, 0.05f);
    TEST("they_end", list.empty());
    add(list, next, a, Vec3(), 7.0f, false);
    TEST("ended_number_is_not_continued", list.size() == 1 && list[0].amount == 7.0f);
    add(list, next, b, Vec3(), 0.0f, false);
    TEST("no_damage_no_number", list.size() == 1);
    for (int i = 0; i < 100; i++) { int fresh = 0; add(list, next, fresh, Vec3(), 1.0f, false); }
    TEST("list_is_bounded", list.size() == MAX_SHOWN);

    printf("\n[Values]\n");
    TEST("nuke_shows_what_was_left", taken(9999.0f, 80.0f) == 80.0f && taken(30.0f, 80.0f) == 30.0f && taken(30.0f, -5.0f) == 0.0f);
    TEST("small_hit_never_reads_0", text(0.2f) == "1" && text(49.6f) == "50");
    TEST("fades", strength(0.0f) == 1.0f && strength(LIFE * 0.75f) < 0.6f && strength(LIFE) == 0.0f);

    printf("\n[On screen]\n");
    const Mat4 view = Mat4::lookAt(Vec3(0, 1, 0), Vec3(0, 1, -10), Vec3(0, 1, 0));
    const Mat4 proj = Mat4::perspective(1.2f, 16.0f / 9.0f, 0.1f, 200.0f);
    float x = 9, y = 9;
    TEST("ahead_is_the_middle", onScreen(view, proj, Vec3(0, 1, -10), x, y) && std::fabs(x) < 1e-4f && std::fabs(y) < 1e-4f);
    TEST("right_and_up", onScreen(view, proj, Vec3(2, 2, -10), x, y) && x > 0.0f && y > 0.0f);
    TEST("behind_is_hidden", !onScreen(view, proj, Vec3(0, 1, 10), x, y));
    TEST("outside_is_hidden", !onScreen(view, proj, Vec3(50, 1, -10), x, y));

    printf("\n%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
