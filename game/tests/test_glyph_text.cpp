// Tests for ui/glyph_text.h: UTF-8 text to the glyph codes both fonts
// draw (caps, Ä Ö Ü, ß as SS, anything else one space).
#include "../src/ui/blitz_egg.h"
#include "ui/glyph_text.h"
#include <cstdio>
#include <vector>

static int fails = 0, passes = 0;
#define TEST(name, cond) do { if (cond) { passes++; printf("  [PASS] %s\n", name); } \
    else { fails++; printf("  [FAIL] %s\n", name); } } while (0)

static std::vector<int> codes(const std::string& s) {
    std::vector<int> out;
    forEachGlyph(s, [&](int c) { out.push_back(c); });
    return out;
}

int main() {
    {
        // The kill-feed easter egg: German lightning kills only, 1 in 50,
        // and drawable in both fonts.
        TEST("blitz_egg_fires_on_roll", BlitzEgg::fires(true, true, 0));
        TEST("blitz_egg_rare", !BlitzEgg::fires(true, true, 1));
        TEST("blitz_egg_german_only", !BlitzEgg::fires(false, true, 0));
        TEST("blitz_egg_lightning_only", !BlitzEgg::fires(true, false, 0));
        TEST("blitz_egg_drawable", isDrawableUpper(BlitzEgg::LINE));
    }
    TEST("ascii_upper", codes("Ab z!") == (std::vector<int>{'A', 'B', ' ', 'Z', '!'}));
    TEST("umlauts_upper", codes("ZURÜCK") == (std::vector<int>{'Z', 'U', 'R', GLYPH_UE, 'C', 'K'}));
    TEST("umlauts_lower_to_upper", codes("äöü") == (std::vector<int>{GLYPH_AE, GLYPH_OE, GLYPH_UE}));
    TEST("umlauts_capital", codes("ÄÖÜ") == (std::vector<int>{GLYPH_AE, GLYPH_OE, GLYPH_UE}));
    TEST("sharp_s_as_SS", codes("Fuß") == (std::vector<int>{'F', 'U', 'S', 'S'}));
    TEST("unknown_is_one_space", codes("a€b") == (std::vector<int>{'A', ' ', 'B'}));
    TEST("cut_sequence_is_one_space", codes(std::string("AB\xC3")) == (std::vector<int>{'A', 'B', ' '}));
    TEST("stray_continuation_byte", codes(std::string("\x9C" "A")) == (std::vector<int>{' ', 'A'}));
    TEST("control_is_space", codes("\tA") == (std::vector<int>{' ', 'A'}));
    TEST("count_by_glyph_not_byte", glyphCount("MENÜ") == 4 && std::string("MENÜ").size() == 5);
    TEST("empty", glyphCount("") == 0);
    TEST("drawable_upper_umlaut", isDrawableUpper("ZURÜCK ZUM MENÜ"));
    TEST("drawable_rejects_lower", !isDrawableUpper("Zurück"));
    TEST("drawable_rejects_unknown", !isDrawableUpper("10 €"));
    printf("glyph_text: %d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
