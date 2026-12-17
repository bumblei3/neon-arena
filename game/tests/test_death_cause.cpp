// test_death_cause.cpp - Game-over death cause text (death_cause.h)
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "../src/gameplay/death_cause.h"
#include "../src/ui/glyph_text.h"
#include <string>

static int testsPassed = 0, testsFailed = 0;

#define TEST(name, expr) do { \
    bool ok_ = (expr); \
    printf("  [%s] %s\n", ok_ ? "PASS" : "FAIL", name); \
    if (ok_) testsPassed++; else testsFailed++; \
} while (0)

static bool eq(const char* a, const char* b) { return std::strcmp(a, b) == 0; }
static const float PI = 3.14159265f;

int main() {
    using namespace DeathCause;
    printf("\n=== Death Cause Tests ===\n");

    // Bot types as in bots.cpp.
    TEST("type0_melee", causeForBotType(0) == HitCause::Melee);
    TEST("type1_shooter", causeForBotType(1) == HitCause::Shooter);
    TEST("type2_tank", causeForBotType(2) == HitCause::Tank);
    TEST("type3_flanker", causeForBotType(3) == HitCause::Flanker);
    TEST("type4_boss", causeForBotType(4) == HitCause::Boss);
    TEST("type5_stealth", causeForBotType(5) == HitCause::Stealth);
    TEST("type6_detector", causeForBotType(6) == HitCause::Detector);
    TEST("untagged_shot_unknown", causeForBotType(-1) == HitCause::Unknown);

    TEST("name_en", eq(causeName(HitCause::Melee, false), "MELEE BOT"));
    TEST("name_de", eq(causeName(HitCause::Melee, true), "NAHKAMPF-BOT"));
    TEST("name_nuke_de", eq(causeName(HitCause::Nuke, true), "EIGENE NUKE"));
    TEST("name_unknown", eq(causeName(HitCause::Unknown, false), "UNKNOWN"));
    TEST("name_lava", eq(causeName(HitCause::Lava, true), "LAVA"));
    TEST("name_slime_de", eq(causeName(HitCause::Slime, true), "SCHLEIM"));
    TEST("name_drown", eq(causeName(HitCause::Drown, false), "DROWNED") &&
                       eq(causeName(HitCause::Drown, true), "ERTRUNKEN"));
    TEST("name_overclock", eq(causeName(HitCause::Overclock, false), "YOUR OWN OVERCLOCK"));
    TEST("name_fall", eq(causeName(HitCause::Fall, false), "FELL") && eq(causeName(HitCause::Fall, true), "ABGESTÜRZT"));
    TEST("name_trap", eq(causeName(HitCause::Hazard, false), "TRAP") && eq(causeName(HitCause::Hazard, true), "FALLE"));
    // Menu font is upper case: no lower case, and every character one
    // both fonts draw (ASCII or Ä Ö Ü, ui/glyph_text.h).
    bool drawable = true;
    for (int c = 0; c <= (int)HitCause::Hazard; c++)
        for (bool de : {false, true})
            if (!isDrawableUpper(causeName((HitCause)c, de))) drawable = false;
    TEST("names_upper_drawable", drawable);

    // Eight 45-degree sectors round the view (hit_direction.h angles).
    TEST("dir_ahead", eq(directionName(0.0f, false), "AHEAD"));
    TEST("dir_ahead_small_left", eq(directionName(-0.3f, false), "AHEAD"));
    TEST("dir_ahead_right", eq(directionName(PI / 4, false), "AHEAD RIGHT"));
    TEST("dir_right", eq(directionName(PI / 2, false), "RIGHT"));
    TEST("dir_behind_right", eq(directionName(3 * PI / 4, false), "BEHIND RIGHT"));
    TEST("dir_behind_pos", eq(directionName(PI, false), "BEHIND"));
    TEST("dir_behind_neg", eq(directionName(-PI, false), "BEHIND"));
    TEST("dir_behind_left", eq(directionName(-3 * PI / 4, false), "BEHIND LEFT"));
    TEST("dir_left", eq(directionName(-PI / 2, false), "LEFT"));
    TEST("dir_ahead_left", eq(directionName(-PI / 4, false), "AHEAD LEFT"));
    TEST("dir_de_behind_left", eq(directionName(-3 * PI / 4, true), "HINTEN LINKS"));
    // Sector edges: just inside 22.5 deg is still AHEAD, just past it is not.
    TEST("dir_edge_inside", eq(directionName(0.39f, false), "AHEAD"));
    TEST("dir_edge_outside", eq(directionName(0.40f, false), "AHEAD RIGHT"));

    LastHit h;
    TEST("last_hit_starts_invalid", !h.valid && !h.hasDirection && h.cause == HitCause::Unknown);

    printf("\n=== Results: %d passed, %d failed ===\n", testsPassed, testsFailed);
    return testsFailed > 0 ? 1 : 0;
}
