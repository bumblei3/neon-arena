// Tests for the numbers on the game over page (gameplay/run_results.h).
#include "gameplay/death_cause.h"
#include "gameplay/run_results.h"
#include "sim/wave_stats.h"
#include <cstdio>

static int fails = 0, passes = 0;
#define TEST(name, cond) do { if (cond) { passes++; printf("  [PASS] %s\n", name); } \
    else { fails++; printf("  [FAIL] %s\n", name); } } while (0)

int main() {
    using namespace RunResults;
    printf("\n[One run]\n");
    TEST("sizes_match_the_enums", WEAPONS == WaveStats::NUM_WEAPONS && CAUSES == (int)DeathCause::HitCause::Hazard + 1);
    Run r;
    TEST("never_fired", accuracy(r, 0) == -1 && accuracy(r, 9) == -1);
    for (int i = 0; i < 3; i++) r.shot(0);
    r.hit(0); r.hit(0); r.shot(-1); r.hit(99);
    TEST("accuracy_rounds", accuracy(r, 0) == 67 && accuracy(r, 1) == -1);
    r.hit(0); r.hit(0);
    TEST("never_over_100", accuracy(r, 0) == 100);
    int pc = 7;
    TEST("unhurt", worstCause(r, &pc) == -1 && pc == 0);
    r.hurt(1, 30.0f); r.hurt(2, 60.0f); r.hurt(1, 10.0f); r.hurt(3, -5.0f);
    TEST("worst_cause", worstCause(r, &pc) == 2 && pc == 60);
    {
        using HC = DeathCause::HitCause;
        Run d;
        TEST("split_unhurt", splitText(damageSplit(d), false).empty());
        d.hurt((int)HC::Shooter, 10); d.hurt((int)HC::Detector, 10); d.hurt((int)HC::Fall, 20); d.hurt((int)HC::Overclock, 20);
        const Split s = damageSplit(d);  // three thirds
        TEST("split_adds_up", s.percent[BOTS] + s.percent[FALLS] + s.percent[OVERCLOCKS] == 100 && s.percent[FALLS] == 33 && s.percent[REST] == 0);
        d.hurt((int)HC::Lava, 40);
        TEST("split_text", splitText(damageSplit(d), true) == "BOTS 20%   STÜRZE 20%   OVERCLOCKS 20%   SONSTIGES 40%");
        TEST("own_nuke_is_no_bot", sourceOf((int)HC::Nuke) == REST && sourceOf((int)HC::Hazard) == REST && sourceOf(0) == REST && sourceOf((int)HC::Boss) == BOTS);
    }
    TEST("time", timeText(0) == "0:00" && timeText(65.9f) == "1:05" && timeText(3725) == "1:02:05");

    printf("\n[List]\n");
    std::vector<Past> all;
    Run a; a.waves = 5; a.score = 900; a.time = 61.5f;
    TEST("counts_once", record(all, a, true) && !record(all, a, true) && all.size() == 1);
    Run q; q.waves = 0;
    TEST("false_start_left_out", !record(all, q, false) && all.size() == 1);
    TEST("death_in_wave_1_counts", record(all, q, true) && all.back().waves == 0);
    Run t; t.waves = 9; t.skip = 1;
    TEST("skipped_runs", !record(all, t, true));
    Run g; g.loadout = 1; g.waves = 3; record(all, g, false);
    Run m; m.onMap = 1; m.waves = 4; record(all, m, false);
    Run h; h.difficulty = 2; h.waves = 2; record(all, h, false);
    TEST("only_the_same_kind", wavesBefore(all, a) == std::vector<int>({5, 0}) && wavesBefore(all, g) == std::vector<int>({3}) &&
                                   wavesBefore(all, m).size() == 1 && wavesBefore(all, h).size() == 1);

    printf("\n[Compare]\n");
    TEST("first", compare({}, 4).first && !compare({}, 4).best);
    const Compare c = compare({2, 8, 5}, 8);
    TEST("equal_is_no_new_best", !c.first && !c.best && c.bestBefore == 8 && c.average == 5.0f);
    TEST("new_best", compare({2, 8, 5}, 9).best);
    std::vector<int> many(30, 2); many.insert(many.end(), 10, 6);
    TEST("average_of_the_last_ten", compare(many, 1).average == 6.0f);

    printf("\n[File]\n");
    const char* path = "test_runs.tmp.dat";
    TEST("round_trip", save(all, path) && load(path).size() == all.size() && load(path)[0].score == 900 && load(path)[0].seconds == 61);
    FILE* f = std::fopen(path, "a"); std::fputs("broken line\n0 0 0 7 1 1 1\n0 0 0 -3 1 1 1\n", f); std::fclose(f);
    TEST("broken_lines_skipped", load(path).size() == all.size() + 1 && load(path).back().waves == 7);
    std::remove(path);
    TEST("missing_file", load(path).empty());
    std::vector<Past> big;
    for (int i = 0; i < 260; i++) { Run x; x.waves = i; record(big, x, true); }
    TEST("keeps_the_newest", big.size() == KEEP && big.back().waves == 259);

    printf("\n%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
