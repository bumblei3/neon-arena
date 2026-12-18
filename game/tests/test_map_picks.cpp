// Tests for the recommended maps (world/map_picks.h).
#include "world/map_picks.h"
#include <cstdio>
#include <set>

static int fails = 0, passes = 0;
#define TEST(name, cond) do { if (cond) { passes++; printf("  [PASS] %s\n", name); } \
    else { fails++; printf("  [FAIL] %s\n", name); } } while (0)

int main() {
    using namespace MapPicks;
    printf("\n[Recommended maps]\n");
    std::set<std::string> names;
    bool rising = true;
    for (int i = 0; i < COUNT; i++) {
        names.insert(PICKS[i].name);
        if (i) rising = rising && (int)PICKS[i].level >= (int)PICKS[i - 1].level;
    }
    TEST("no_map_twice", (int)names.size() == COUNT);
    TEST("easiest_first", rising);

    const std::vector<std::string> maps = {"aggressor", "oa_dm1", "oa_dm7", "zzz"};
    TEST("picks_on_top_rest_in_order",
         sorted(maps) == (std::vector<std::string>{"oa_dm1", "oa_dm7", "aggressor", "zzz"}));
    TEST("installed_count", installed(maps) == 2 && installed({}) == 0);
    TEST("nothing_installed", sorted({}).empty() && turn(3, {}).empty() && turn(3, {"zzz"}).empty());

    const std::vector<std::string> all(names.begin(), names.end());
    std::set<std::string> seen;
    for (int n = 0; n < COUNT; n++) seen.insert(turn(n, all));
    TEST("every_pick_in_turn", (int)seen.size() == COUNT && turn(0, all) == turn(COUNT, all));
    bool ok = true;
    for (int n = -3; n < 40; n++) { const std::string t = turn(n, maps); ok = ok && (t == "oa_dm1" || t == "oa_dm7"); }
    TEST("missing_ones_skipped", ok);

    printf("\n%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
