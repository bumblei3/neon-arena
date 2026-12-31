// test_wave_stats.cpp - per-wave playtest stats (bins, counters, log line)
#include <cstdio>
#include <cstring>
#include <string>
#include "../src/sim/wave_stats.h"
#include "../src/sim/shop_stats.h"
#include "../src/sim/playtest.h"

static int passed = 0, failed = 0;

#define T(name, expr) do { \
    printf("  Running %s... ", name); \
    fflush(stdout); \
    if (expr) { printf("PASSED\n"); passed++; } \
    else { printf("FAILED\n"); failed++; } \
} while (0)

static bool has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

int main() {
    printf("\n[Distance Bands]\n");
    const float s = PlaytestSimulator::kAimFalloffStart, e = PlaytestSimulator::kAimFalloffEnd;
    T("near_at_falloff_start", WaveStats::distBin(s) == WaveStats::NEAR && WaveStats::distBin(0.0f) == WaveStats::NEAR);
    T("mid_between", WaveStats::distBin(s + 0.1f) == WaveStats::MID && WaveStats::distBin(e) == WaveStats::MID);
    T("far_beyond_end", WaveStats::distBin(e + 0.1f) == WaveStats::FAR);
    T("no_target_is_far", WaveStats::distBin(-1.0f) == WaveStats::FAR);

    printf("\n[Counting]\n");
    WaveStats w;
    w.shot(WaveStats::RAIL, WaveStats::NEAR);
    T("inactive_ignores", w.shots(WaveStats::RAIL, WaveStats::NEAR) == 0 && w.end("cleared").empty());
    w.begin(3, "ghost", "oa_dm1");
    T("active_after_begin", w.active() && w.wave() == 3);
    w.shot(WaveStats::SNIPER, WaveStats::NEAR);
    w.shot(WaveStats::SNIPER, WaveStats::NEAR);
    w.shot(WaveStats::SNIPER, WaveStats::FAR);
    w.hit(WaveStats::SNIPER, WaveStats::NEAR);
    w.shot(WaveStats::RAIL, 7);  // bad bin ignored
    w.kill();
    w.kill();
    w.damageTaken(12.4f);
    w.damageTaken(-5.0f);        // healing is not damage
    w.down();
    w.tick(1.25f);
    w.tick(0.5f);
    T("counts_per_bin", w.shots(WaveStats::SNIPER, WaveStats::NEAR) == 2 &&
                        w.shots(WaveStats::SNIPER, WaveStats::FAR) == 1 &&
                        w.hits(WaveStats::SNIPER, WaveStats::NEAR) == 1);
    std::string line = w.end("failed");
    printf("    %s\n", line.c_str());
    T("line_header", has(line, "WaveStats: wave=3 result=failed loadout=ghost map=oa_dm1 time=1.8 kills=2 downs=1 dmg_taken=12"));
    T("line_weapon", has(line, " sniper_shots=2,0,1 sniper_hits=1,0,0"));
    T("unfired_weapons_left_out", !has(line, "rail_") && !has(line, "lg_") && !has(line, "plasma_"));
    T("not_resumed", !has(line, "resumed"));
    T("damage_by_kind", has(line, " dmg_melee=0 dmg_shot=0 dmg_other=12"));
    T("inactive_after_end", !w.active() && w.end("cleared").empty());

    printf("\n[Begin Resets]\n");
    w.begin(4, "arena", "", true);
    w.shot(WaveStats::LIGHTNING, WaveStats::MID);
    line = w.end("quit");
    T("flat_map_name", has(line, "wave=4 result=quit loadout=arena map=flat time=0.0 kills=0 downs=0 dmg_taken=0"));
    T("resumed_flag", has(line, " resumed=1"));
    T("no_kinds_without_damage", !has(line, "dmg_melee"));
    T("previous_counts_gone", !has(line, "sniper_") && has(line, " lg_shots=0,1,0 lg_hits=0,0,0"));

    printf("\n[Difficulty]\n");
    w.begin(2, "arena", "");
    line = w.end("cleared");
    T("easy_not_written", !has(line, "difficulty"));
    w.begin(2, "arena", "");
    w.setDifficulty("hard");
    line = w.end("cleared");
    T("hard_written", has(line, " difficulty=hard"));
    w.begin(3, "arena", "");
    line = w.end("cleared");
    T("begin_resets_to_easy", !has(line, "difficulty"));
    T("no_stakes_not_written", !has(line, "stakes"));
    w.begin(4, "arena", "");
    w.setStakes(2);
    line = w.end("cleared");
    T("stakes_written", has(line, " stakes=2"));
    w.begin(5, "arena", "");
    line = w.end("cleared");
    T("begin_resets_stakes", !has(line, "stakes"));
    T("no_start_health_not_written", !has(line, "hp_start"));
    w.begin(6, "arena", "");
    w.setStartHealth(55.0f, 110.0f);
    line = w.end("failed");
    T("start_health_written", has(line, " hp_start=55 hp_max=110"));
    w.begin(7, "arena", "");
    line = w.end("cleared");
    T("begin_resets_start_health", !has(line, "hp_start"));

    printf("\n[Damage Kinds]\n");
    w.begin(1, "arena", "oa_dm7");
    w.damageTaken(10.0f, WaveStats::MELEE);
    w.damageTaken(7.0f, WaveStats::SHOT);
    w.damageTaken(30.0f, WaveStats::OTHER);
    w.damageTaken(5.0f, WaveStats::MELEE);
    line = w.end("failed");
    T("kinds_add_up", has(line, " dmg_taken=52 dmg_melee=15 dmg_shot=7 dmg_other=30"));
    T("no_fall_no_overclock", !has(line, "dmg_fall") && !has(line, "dmg_oc"));
    w.begin(2, "arena", "wrackdm17");
    w.damageTaken(25.0f, WaveStats::FALL);
    w.damageTaken(8.0f, WaveStats::OVERCLOCK);
    w.damageTaken(2.0f, WaveStats::OTHER);
    line = w.end("quit");
    T("falls_and_overclocks_named", has(line, " dmg_other=35 dmg_fall=25 dmg_oc=8"));

    printf("\n[Specials and kills without a shot]\n");
    w.begin(4, "arena", "am_galmevish");
    w.kill();
    for (int i = 0; i < 5; i++) w.kill(true);  // Nuclear Blast
    w.special(WaveStats::NUKE);
    w.special(WaveStats::TIME_SLOW);
    w.special(WaveStats::TIME_SLOW);
    line = w.end("cleared");
    T("noshot_kills", has(line, " kills=6 ") && has(line, " kills_noshot=5"));
    T("specials_listed", has(line, " specials=nuke:1,timeslow:2"));
    w.begin(5, "arena", "am_galmevish");
    line = w.end("cleared");
    T("specials_reset", !has(line, "specials=") && !has(line, "kills_noshot"));
    T("inactive_special_ignored", w.specialCount(WaveStats::NUKE) == 0);

    printf("\n[Log File]\n");
    const char* path = "test_wave_stats.log";
    remove(path);
    T("append_two_lines", WaveStats::appendLine(path, "a") && WaveStats::appendLine(path, "b"));
    char buf[16] = {};
    FILE* f = fopen(path, "r");
    size_t n = f ? fread(buf, 1, sizeof(buf) - 1, f) : 0;
    if (f) fclose(f);
    T("file_content", n == 4 && strcmp(buf, "a\nb\n") == 0);
    remove(path);
    T("bad_path_fails", !WaveStats::appendLine("/nonexistent-dir/x.log", "a"));

    printf("\n[Shop Stats]\n");
    ShopStats shop;
    T("closed_shop_no_line", shop.close(0, 1.0).empty());
    shop.bought("health");  // ignored while closed
    shop.open(4, "arena", 3, "Glass Cannon", "", 10.0);
    shop.bought("health");
    shop.bought("Glass Cannon", true);
    line = shop.close(1, 22.5);
    printf("    %s\n", line.c_str());
    T("shop_header", has(line, "ShopStats: wave=4 loadout=arena points=3 left=1 time=12.5"));
    T("shop_offers", has(line, " offers=Glass_Cannon|-"));
    T("shop_bought", has(line, " bought=health,oc:Glass_Cannon"));
    T("shop_closes_once", shop.close(1, 30.0).empty());
    shop.open(5, "ghost", 2, "Overdrive", "Feedback Loop", 0.0);
    T("shop_reopen_resets", shop.overclocksBought() == 0);
    line = shop.close(2, 4.0);
    T("shop_nothing_bought", has(line, " bought=-") && has(line, "offers=Overdrive|Feedback_Loop"));
    T("shop_not_wavestats", line.rfind("WaveStats:", 0) != 0);

    printf("\n=== Wave stats tests: %d passed, %d failed ===\n", passed, failed);
    return failed ? 1 : 0;
}
