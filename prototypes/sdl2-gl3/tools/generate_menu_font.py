#!/usr/bin/env python3
"""Bake the menu font atlas (DejaVu Sans Mono Bold, ASCII 32-126).

The game renders menus from a pre-rasterized glyph atlas
(assets/fonts/menu_atlas.png) instead of the 5x7 bitmap font, so no
SDL_ttf/FreeType dependency is needed at runtime. Regenerate after
changing FONT_SIZE/PAD or the source font; keep the constants in
src/menu_text.cpp (MENU_FONT_COLS/CELL_W/CELL_H/ADVANCE_PX) in sync
with the printed values.

Usage: python3 tools/generate_menu_font.py [path-to-ttf]
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

FONT_SIZE = 48
PAD = 6
COLS = 10
FIRST = 32
LAST = 126

CANDIDATES = [
    "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf",
    "/usr/share/fonts/truetype/liberation/LiberationMono-Bold.ttf",
    "/Library/Fonts/DejaVuSansMono-Bold.ttf",
    "C:/Windows/Fonts/consola.ttf",
]


def find_font() -> Path:
    if len(sys.argv) > 1:
        return Path(sys.argv[1])
    for cand in CANDIDATES:
        p = Path(cand)
        if p.exists():
            return p
    raise SystemExit("no candidate font found; pass a .ttf path as argument")


def main() -> None:
    font_path = find_font()
    font = ImageFont.truetype(str(font_path), FONT_SIZE)
    ascent, descent = font.getmetrics()
    advance = font.getlength("M")  # monospace: same for every glyph
    cell_w = int(advance + 0.5) + 2 * PAD
    cell_h = ascent + descent + 2 * PAD
    count = LAST - FIRST + 1
    rows = (count + COLS - 1) // COLS

    atlas = Image.new("L", (COLS * cell_w, rows * cell_h), 0)
    draw = ImageDraw.Draw(atlas)
    for i in range(count):
        col, row = i % COLS, i // COLS
        draw.text(
            (col * cell_w + PAD, row * cell_h + PAD),
            chr(FIRST + i),
            font=font,
            fill=255,
            anchor="la",
        )

    out = Path(__file__).resolve().parent.parent / "assets" / "fonts" / "menu_atlas.png"
    out.parent.mkdir(parents=True, exist_ok=True)
    atlas.save(out)
    print(f"font: {font_path}")
    print(f"atlas: {out} {atlas.width}x{atlas.height}")
    print(f"MENU_FONT_COLS={COLS} MENU_FONT_CELL_W={cell_w} "
          f"MENU_FONT_CELL_H={cell_h} MENU_FONT_ADVANCE_PX={advance:.3f}")


if __name__ == "__main__":
    main()
