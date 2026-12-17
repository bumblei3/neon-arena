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
    TEST("save_state", validState(true, 1, 1) && validState(true, 2, 3) && !validState(true, 0, 0) && !validState(true, 3, 1) &&
         !validState(true, 1, 0) && !validState(true, 1, 4) && validState(false, 4, 3) && validState(false, 6, 3) && !validState(false, 7, 1));
    TEST("arena_steps_through_six", step(count(false), 1, 1) == 2 && step(count(false), 6, 1) == 1 && step(count(false), 1, -1) == 6);
    TEST("ghost_steps_through_two", step(count(true), 2, 1) == 1 && step(count(true), 1, -1) == 2);
    TEST("fork_grows", forkBots(3, 1) == 1 && forkBots(3, 3) == 3 && forkBots(4, 3) == 0 && forkBots(0, 0) == 0);
    TEST("focus_grows_with_time", focusScale(4, 3, 0.0f) == 1.0f && focusScale(4, 3, FOCUS_SECONDS) == 2.0f &&
         focusScale(4, 3, 99.0f) == 2.0f && focusScale(4, 1, 99.0f) < focusScale(4, 2, 99.0f));
    TEST("focus_only_on_its_path", focusScale(3, 3, 9.0f) == 1.0f && focusScale(0, 0, 9.0f) == 1.0f && pierceBots(4, 3) == 0 && arcBots(3, 3) == 0);
    TEST("seeker_turns_harder", seekTurn(5, 1) > 0.0f && seekTurn(5, 2) > seekTurn(5, 1) && seekTurn(5, 3) > seekTurn(5, 2) &&
         seekTurn(6, 3) == 0.0f && seekTurn(0, 0) == 0.0f);
    TEST("blast_grows", blastShare(6, 1) == 0.30f && blastShare(6, 3) == 0.60f && blastShare(6, 2) > blastShare(6, 1) &&
         blastShare(5, 3) == 0.0f && blastShare(0, 0) == 0.0f);
    TEST("plasma_paths_change_nothing_else", pierceBots(5, 3) == 0 && arcBots(6, 3) == 0 && forkBots(5, 3) == 0 &&
         focusScale(6, 3, 9.0f) == 1.0f);
    TEST("plasma_texts", text(false, 5, 1, false) == "PLASMA STEERS TO BOTS, 86 DEG/S" &&
         text(false, 6, 3, true) == "EINSCHLAG TRIFFT DEN UMKREIS, 60% SCHADEN" &&
         std::string(name(false, 5, true)) == "PL SUCHER" && std::string(name(false, 6, false)) == "PL BLAST");
    TEST("text_names_the_level", text(false, 1, 1, false) == "ALSO HITS 1 BOT BEHIND" &&
         text(false, 2, 3, false) == "JUMPS TO 3 BOTS NEARBY, 50% DAMAGE" &&
         text(true, 2, 2, false) == "A KILL STUNS NEARBY BOTS 1.5S");
    printf("\n%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
