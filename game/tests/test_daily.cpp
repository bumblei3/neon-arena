// Tests for the daily challenge (gameplay/daily.h).
#include "gameplay/daily.h"
#include <cstdio>
#include <cstring>
#include <set>

static int fails = 0, passes = 0;
#define TEST(name, cond) do { if (cond) { passes++; printf("  [PASS] %s\n", name); } \
    else { fails++; printf("  [FAIL] %s\n", name); } } while (0)

int main() {
    using namespace Daily;
    printf("\n[Dates]\n");
    TEST("epoch", dayNumber(19700101) == 0 && keyOfDay(0) == 19700101);
    TEST("leap_day", keyOfDay(dayNumber(20280228) + 1) == 20280229 && keyOfDay(dayNumber(20280229) + 1) == 20280301);
    TEST("new_year", keyOfDay(dayNumber(20261231) + 1) == 20270101);
    bool round = true;
    for (int n = dayNumber(20260101); n < dayNumber(20300101); n++) round = round && dayNumber(keyOfDay(n)) == n;
    TEST("round_trip_four_years", round);
    TEST("valid_key", validKey(20261216) && !validKey(20260230) && !validKey(0) && !validKey(20261301));
    TEST("today_is_valid", validKey(today()));
    TEST("date_text", dateText(20261216, true) == "16.12.2026" && dateText(20261216, false) == "2026-12-16");

    printf("\n[Rules]\n");
    bool noRepeat = true, allInTurn = true, mapMoves = true;
    const int start = dayNumber(20261214) / 7 * 7;
    for (int n = start; n < start + 700; n++)
        for (int d = 1; d < RULES; d++) noRepeat = noRepeat && ruleIndex(keyOfDay(n)) != ruleIndex(keyOfDay(n + d));
    for (int w = 0; w < 100; w++) {
        std::set<int> seen;
        for (int d = 0; d < RULES; d++) seen.insert(ruleIndex(keyOfDay(start + w * 7 + d)));
        allInTurn = allInTurn && (int)seen.size() == RULES;
    }
    for (int n = start; n < start + 80; n++) {
        const int k = keyOfDay(n);
        if (ruleOf(k).onMap) mapMoves = mapMoves && ruleRound(keyOfDay(n + RULES)) == ruleRound(k) + 1;
    }
    TEST("same_rule_eight_days_apart", noRepeat);
    TEST("every_rule_once_in_eight_days", allInTurn);
    TEST("map_moves_on_each_round", mapMoves);
    TEST("rules_on_fixed_days", !strcmp(ruleOf(20261216).key, "double") && ruleOf(20261217).onMap);
    bool filled = true;
    std::set<std::string> keys;
    for (int i = 0; i < RULES; i++) {
        const Rule& r = rule(i);
        filled = filled && r.key && !strchr(r.key, ' ') && r.name && r.nameDe && r.text && r.textDe && r.health > 0 && r.score >= 1.0f;
        keys.insert(r.key);
    }
    TEST("rules_filled_in", filled && (int)keys.size() == RULES);

    printf("\n[Draws]\n");
    Rng a(mix(20261216, 5, 1)), b(mix(20261216, 5, 1)), c(mix(20261217, 5, 1)), d(mix(20261216, 6, 1)), e(mix(20261216, 5, 2));
    const int va = a();
    TEST("same_day_same_draw", va == b());
    TEST("other_day_wave_salt_differ", va != c() && va != d() && va != e());
    std::set<int> offers;
    bool positive = true;
    for (int w = 1; w < 60; w++) { Rng r(mix(20261216, w, 100)); const int v = r(); positive = positive && v >= 0; offers.insert(v % 8); }
    TEST("draws_spread", positive && offers.size() == 8);

    printf("\n[Results]\n");
    std::vector<Result> all;
    TEST("first_is_best", record(all, 20261215, 500, 4) && all[0].tries == 1);
    TEST("worse_counts_as_try", !record(all, 20261215, 300, 6) && all[0].score == 500 && all[0].waves == 4 && all[0].tries == 2);
    TEST("better_replaces", record(all, 20261215, 900, 7) && all[0].waves == 7 && all[0].tries == 3);
    record(all, 20261216, 100, 1);
    TEST("newest_first", all[0].key == 20261216 && find(all, 20261215)->score == 900 && !find(all, 20261214));
    const std::string path = "test_daily.tmp.dat";
    TEST("save_twice", save(all, path) && save(all, path));
    const auto back = load(path);
    TEST("load_back", back.size() == 2 && back[0].key == 20261216 && back[1].score == 900 && back[1].tries == 3);
    if (FILE* f = fopen(path.c_str(), "w")) { fprintf(f, "20260230 5 1 1\n20261210 50 2 1\ngarbage"); fclose(f); }
    TEST("bad_lines_dropped", load(path).size() == 1);
    std::remove(path.c_str());
    TEST("missing_file_is_empty", load(path).empty());
    for (int i = 0; i < 80; i++) record(all, keyOfDay(dayNumber(20270101) + i), 1, 1);
    TEST("old_days_dropped", all.size() == KEEP && all[0].key == keyOfDay(dayNumber(20270101) + 79));

    printf("\n%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
