// Tests for the weapon paths (gameplay/weapon_spec.h).
#include "gameplay/weapon_spec.h"
#include <cstdio>

static int fails = 0, passes = 0;
#define TEST(name, cond) do { if (cond) { passes++; printf("  [PASS] %s\n", name); } \
    else { fails++; printf("  [FAIL] %s\n", name); } } while (0)

int main() {
    using namespace WeaponSpec;
    printf("\n[Weapon paths]\n");
    TEST("arena_from_wave_9", !offered(false, 8) && offered(false, 9) && offered(false, 30));
    TEST("ghost_from_wave_3", !offered(true, 2) && offered(true, 3));
    TEST("cost_rises", cost(0) == 2 && cost(1) == 4 && cost(2) == 6);
    TEST("buy_needs_points_and_room", !canBuy(1, 0) && canBuy(2, 0) && !canBuy(3, 1) && !canBuy(99, LEVELS));
    TEST("no_path_changes_nothing", pierceBots(0, 0) == 0 && arcBots(0, 0) == 0 && killStun(0, 0) == 0.0f &&
         sniperLockout(true, true, 0, 0) == GhostRules::SNIPER_KILL_LOCKOUT);
    TEST("paths_exclude_each_other", pierceBots(2, 3) == 0 && arcBots(1, 3) == 0 && killStun(1, 3) == 0.0f &&
         sniperLockout(true, true, 2, 3) == GhostRules::SNIPER_KILL_LOCKOUT);
    bool grows = true;
    for (int l = 2; l <= LEVELS; l++)
        grows = grows && pierceBots(1, l) > pierceBots(1, l - 1) && arcBots(2, l) > arcBots(2, l - 1) &&
                killStun(2, l) > killStun(2, l - 1) && sniperLockout(true, true, 1, l) < sniperLockout(true, true, 1, l - 1);
    TEST("every_level_is_better", grows);
    TEST("hunter_hit_faster_miss_not", sniperLockout(true, false, 1, 1) < GhostRules::SNIPER_HIT_LOCKOUT &&
         sniperLockout(true, false, 1, 3) < sniperLockout(true, false, 1, 1) &&
         sniperLockout(false, false, 1, 3) == GhostRules::SNIPER_MISS_LOCKOUT);
    TEST("save_state", validState(1, 1) && validState(2, 3) && !validState(0, 0) && !validState(3, 1) &&
         !validState(1, 0) && !validState(1, 4));
    TEST("text_names_the_level", text(false, 1, 1, false) == "ALSO HITS 1 BOT BEHIND" &&
         text(false, 2, 3, false) == "JUMPS TO 3 BOTS NEARBY, 50% DAMAGE" &&
         text(true, 2, 2, false) == "A KILL STUNS NEARBY BOTS 1.5S");
    printf("\n%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
