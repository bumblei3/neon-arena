// Tests for the pace rival (gameplay/rival.h).
#include "gameplay/rival.h"
#include <cstdio>
#include <string>

static int fails = 0, passes = 0;
#define TEST(name, cond) do { if (cond) { passes++; printf("  [PASS] %s\n", name); } \
    else { fails++; printf("  [FAIL] %s\n", name); } } while (0)

static Rival::Pace run(int waves, float secPerWave, int ptsPerWave) {
    Rival::Pace p;
    for (int w = 1; w <= waves; w++) p.clear(w, w * secPerWave, w * ptsPerWave);
    return p;
}

int main() {
    using namespace Rival;
    std::vector<Entry> all;
    printf("\n[Pace]\n");
    Pace p;
    p.clear(1, 10, 100);
    p.clear(3, 30, 300);  // a jump: not kept
    TEST("pace_in_order_only", p.waves == 1);

    printf("\n[Record]\n");
    TEST("first_run_is_rival", record(all, 0, 0, "", run(10, 20, 1000), 10) && all.size() == 1 && all[0].map == "flat");
    TEST("fewer_waves_not", !record(all, 0, 0, "", run(9, 10, 5000), 9));
    TEST("same_waves_lower_score_not", !record(all, 0, 0, "flat", run(10, 10, 900), 10));
    TEST("same_waves_higher_score", record(all, 0, 0, "flat", run(10, 30, 1100), 10) && all[0].finalScore() == 11000);
    TEST("more_waves", record(all, 0, 0, "", run(12, 30, 100), 12) && all[0].waves() == 12 && all.size() == 1);
    TEST("other_kind_own_entry", record(all, 1, 0, "oa_dm7", run(5, 20, 100), 5) && all.size() == 2);
    TEST("pace_with_gap_not", !record(all, 0, 2, "", p, 3));
    TEST("nothing_cleared_not", !record(all, 0, 2, "", run(0, 1, 1), 0));
    TEST("find_by_kind", find(all, 1, 0, "oa_dm7") && !find(all, 1, 0, "") && !find(all, 0, 1, ""));

    printf("\n[Gap]\n");
    const Entry* r = find(all, 0, 0, "");  // 12 waves, 30 s and 100 points a wave
    const Pace me = run(6, 25, 150);
    TEST("no_rival_nothing", gap(nullptr, me, 3).kind == Gap::NONE && line(nullptr, gap(nullptr, me, 3), false).empty());
    TEST("before_first_clear", gap(r, me, 0).kind == Gap::AHEAD_OF_START &&
                                   line(r, gap(r, me, 0), false) == "RIVAL: 12 WAVES, 1200");
    Gap g = gap(r, me, 4);
    TEST("at_wave_faster_more_points", g.kind == Gap::AT_WAVE && g.wave == 4 && g.seconds == -20.0f && g.points == 200 && ahead(g));
    TEST("line_en", line(r, g, false) == "RIVAL W4  -0:20  +200");
    TEST("line_de", line(r, g, true) == "RIVALE W4  -0:20  +200");
    const Pace slow = run(3, 70, 50);
    Gap s = gap(r, slow, 3);
    TEST("behind", !ahead(s) && line(r, s, false) == "RIVAL W3  +2:00  -150");
    TEST("resumed_without_pace", gap(r, slow, 5).kind == Gap::NONE);
    const Pace far = run(14, 30, 100);
    Gap b = gap(r, far, 14);
    TEST("beaten", b.kind == Gap::BEATEN && b.wave == 2 && ahead(b) && line(r, b, true) == "RIVALE GESCHLAGEN  +2 WELLEN");
    TEST("beaten_one", line(r, gap(r, far, 13), false) == "RIVAL BEATEN  +1 WAVE");

    printf("\n[Game over]\n");
    TEST("outcome_first", outcome(nullptr, 3, 100).kind == Outcome::FIRST &&
                              outcomeText(outcome(nullptr, 3, 100), false) == "YOUR FIRST RIVAL OF THIS KIND");
    TEST("outcome_none_without_a_wave", outcome(r, 0, 0).kind == Outcome::NONE && outcomeText(outcome(r, 0, 0), true).empty());
    TEST("outcome_beaten", outcomeText(outcome(r, 15, 0), true) == "RIVALE GESCHLAGEN: +3 WELLEN");
    TEST("outcome_beaten_on_points", outcome(r, 12, 5000).kind == Outcome::BEATEN && outcome(r, 12, 5000).waves == 0);
    TEST("outcome_short", outcomeText(outcome(r, 11, 99999), false) == "1 WAVE SHORT OF YOUR RIVAL");
    TEST("outcome_same_waves_fewer_points", outcome(r, 12, 100).kind == Outcome::SHORT && outcome(r, 12, 100).waves == 0);

    printf("\n[File]\n");
    const std::string path = "test_rival.tmp";
    TEST("save", save(all, path));
    std::vector<Entry> back = load(path);
    TEST("load_same", back.size() == 2 && back[0].waves() == 12 && back[0].finalScore() == 1200 &&
                          back[1].map == "oa_dm7" && back[1].loadout == 1 && std::fabs(back[0].time[2] - 90.0f) < 0.05f);
    FILE* f = std::fopen(path.c_str(), "a");
    std::fprintf(f, "0 1 flat 3 10.0 100 broken\n");
    std::fclose(f);
    TEST("broken_line_keeps_the_rest", load(path).size() == 2);
    std::remove(path.c_str());
    TEST("missing_file_empty", load(path).empty());

    printf("\nrival: %d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
