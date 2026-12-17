// glyph_text.h - Turns UTF-8 text into the glyph codes both fonts draw.
//
// Both fonts are caps-only: a-z come out as A-Z. Beyond ASCII they know
// the German umlauts: Ä/ä, Ö/ö, Ü/ü map to GLYPH_AE / GLYPH_OE / GLYPH_UE,
// and ß becomes "SS" (its usual all-caps spelling). Any other non-ASCII
// character (or a broken sequence, say from a byte-wise substr) becomes one
// space, so a label never shifts by more than one cell.
#pragma once
#include <string>

constexpr int GLYPH_AE = 128;
constexpr int GLYPH_OE = 129;
constexpr int GLYPH_UE = 130;

// Calls emit(code) once per glyph, code in 32-126 or GLYPH_AE..GLYPH_UE.
template <typename F>
void forEachGlyph(const std::string& text, F emit) {
    const size_t n = text.size();
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)text[i];
        if (c < 0x80) {
            if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 'a' + 'A');
            emit(c < 32 || c == 127 ? ' ' : (int)c);
            continue;
        }
        if (c == 0xC3 && i + 1 < n) {
            unsigned char d = (unsigned char)text[i + 1];
            int code = 0;
            switch (d) {
                case 0x84: case 0xA4: code = GLYPH_AE; break;  // Ä ä
                case 0x96: case 0xB6: code = GLYPH_OE; break;  // Ö ö
                case 0x9C: case 0xBC: code = GLYPH_UE; break;  // Ü ü
                case 0x9F: emit('S'); code = 'S'; break;       // ß
                default: break;
            }
            if (code) {
                emit(code);
                i++;
                continue;
            }
        }
        // Unknown: skip the continuation bytes of this sequence, draw a space.
        while (i + 1 < n && ((unsigned char)text[i + 1] & 0xC0) == 0x80) i++;
        emit(' ');
    }
}

// Number of glyphs forEachGlyph would emit.
inline int glyphCount(const std::string& text) {
    int count = 0;
    forEachGlyph(text, [&](int) { count++; });
    return count;
}

// True if text is upper case and every character is one both fonts draw
// (so no glyph falls back to a space). For tests of menu/HUD texts.
inline bool isDrawableUpper(const std::string& text) {
    int spaces = 0, spaceGlyphs = 0;
    for (char c : text) {
        if (c >= 'a' && c <= 'z') return false;
        if (c == ' ') spaces++;
    }
    forEachGlyph(text, [&](int code) { if (code == ' ') spaceGlyphs++; });
    return spaceGlyphs == spaces;
}
