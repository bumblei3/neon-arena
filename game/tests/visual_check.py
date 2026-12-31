#!/usr/bin/env python3
"""Visual check: screenshot fixed scenes under Xvfb, check them, make a contact sheet.

Each scene starts the game with fixed options (--arena/--ghost,
--look dx dy, --weapon N, --fire, --arena-map, --map-select) and saves
one frame with --screenshot. Automatic checks:

  - every scene saved its frame and the frame is not blank
  - looking down shows more floor than straight ahead, looking up less
    (the flat arena floor is brighter than the sky): catches an
    inverted mouse pitch like the one after the lookAt fix
  - turning right moves the view: the frame differs from straight ahead
  - behind an open menu page no wave starts (one did after 3 s; its bots
    killed the player and the game over deleted the savegame)

Everything else (weapon placement, menus, map look) is for a human:
open the contact sheet. The game window always goes to Xvfb
(SDL_VIDEO_DRIVER=x11, WAYLAND_DISPLAY removed), never to the desktop,
sound goes to SDL's dummy driver, and each scene runs in a fresh
directory so local options do not leak in.

Usage: tests/visual_check.py [--binary PATH] [--out DIR] [--only NAME,...] [--jobs N]
Scenes run N at a time (default: one per four cores, at most 6).
Needs xvfb-run and Pillow. Exit code 1 if a check fails.
"""
import argparse
import itertools
import os
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
PROTO = HERE.parent

# name, game arguments, options file lines (None = defaults), needs OA maps
SCENES = [
    ("menu", [], None, False),
    ("map_select", ["--map-select"], None, False),
    ("options", ["--options"], None, False),
    ("achievements", ["--achievements"], None, False),
    ("upgrades", ["--arena", "--upgrades"], None, False),
    ("upgrades_ghost", ["--ghost", "--upgrades"], None, False),
    ("arena_railgun", ["--arena", "--weapon", "1"], None, False),
    ("arena_lightning_fire", ["--arena", "--weapon", "2", "--fire"], None, False),
    ("arena_plasma_fire", ["--arena", "--weapon", "3", "--fire"], None, False),
    # The lightning at a bot out of its reach: grey fizzle, HUD hint.
    ("lightning_too_far", ["--arena", "--weapon", "2", "--fire", "--look", "-330", "0"], None, False),
    # Surge (amber, tougher) and Frost (icy, slower) drones, mod_drones.h.
    ("arena_surge", ["--arena", "--start-wave", "6", "--modifier", "11"], None, False),
    ("arena_frost", ["--arena", "--start-wave", "6", "--modifier", "12"], None, False),
    ("ghost", ["--ghost"], None, False),
    # Special boxes and the tip naming one (crowd close by).
    ("specials_tip", ["--arena", "--start-wave", "9"], ["lang_de 1", "stealth_hints_arena 3"], False),
    ("specials_large", ["--ghost", "--start-wave", "9"], ["lang_de 1", "large_hud 1", "stealth_hints_ghost 3"], False),
    # Stealth bot (wave 6+): explained on the HUD, see-through for Ghost only.
    ("stealth_arena", ["--arena", "--start-wave", "6"], ["lang_de 1"], False),
    ("stealth_ghost", ["--ghost", "--start-wave", "6"], ["lang_de 1"], False),
    ("look_down", ["--ghost", "--look", "0", "300"], None, False),
    ("look_up", ["--ghost", "--look", "0", "-300"], None, False),
    ("look_right", ["--ghost", "--look", "400", "0"], None, False),
    ("map_oa_dm1", ["--arena-map", "oa_dm1"], None, True),
    ("map_oa_dm1_classic", ["--arena-map", "oa_dm1"], ["map_neon 0"], True),
    # German: umlauts in both fonts (ZURÜCK, MENÜ, ERHÖHEN, ...).
    ("menu_de", [], ["lang_de 1"], False),
    ("options_de", ["--options"], ["lang_de 1"], False),
    ("upgrades_de", ["--arena", "--upgrades"], ["lang_de 1"], False),
    # Late shop: weapon path and masterpiece (masterpiece.h), six rows.
    ("masterpiece", ["--arena", "--start-wave", "11", "--spec", "3,3", "--upgrades"], None, False),
    ("masterpiece_de", ["--arena", "--start-wave", "11", "--overclock", "0,5", "--spec", "3,3", "--masterpiece", "7", "--masterpiece", "2", "--upgrades"], ["lang_de 1"], False),
    # Killed by a crowd and by the Feedback Loop of shots into the sky.
    ("game_over", ["--arena", "--start-wave", "12", "--overclock", "0,0,0", "--weapon", "1", "--fire", "--look", "0", "-300"], ["lang_de 1"], False),
    # Title card (ui/splash.h), about halfway: band open, title and subtitle.
    ("splash", ["--splash"], None, False),
]
FRAME = 150
# Scenes saved at another frame: the title card is shut by frame 150, the
# stealth bot has run past the player and a crowd has killed them.
SCENE_FRAME = {"splash": 90, "game_over": 600, "stealth_arena": 70, "stealth_ghost": 70,
               "specials_tip": 80, "specials_large": 80}
# Menu pages left open for 6 s: the break before a wave is 3 s.
IDLE_PAGES = ["--options", "--achievements", "--daily-page", "--map-select"]
IDLE_FRAME = 360


def oa_maps_available():
    base = os.environ.get("NEON_OA_BASE", "/usr/share/games/openarena/baseoa")
    return any(Path(base).glob("*.pk3"))


def sdl_env():
    env = dict(os.environ)
    env.pop("WAYLAND_DISPLAY", None)
    # Never the desktop: X11 inside Xvfb, no sound on the speakers.
    env["SDL_VIDEO_DRIVER"] = env["SDL_VIDEODRIVER"] = "x11"
    env["SDL_AUDIO_DRIVER"] = env["SDL_AUDIODRIVER"] = "dummy"
    prefix = env.get("SDL3_PREFIX") or str(Path.home() / ".local/opt/neon-sdl3")
    libs = [f"{prefix}/lib/x86_64-linux-gnu", f"{prefix}/lib"]
    if env.get("LD_LIBRARY_PATH"):
        libs.append(env["LD_LIBRARY_PATH"])
    env["LD_LIBRARY_PATH"] = ":".join(libs)
    return env


# Each scene its own X display: xvfb-run -a alone picks the same one twice
# when several start at once.
DISPLAYS = itertools.count(300 + os.getpid() % 300 * 100)


def run_scene(binary, name, args, cfg, out_dir, env, frame=FRAME):
    png = out_dir / f"{name}.png"
    png.unlink(missing_ok=True)
    with tempfile.TemporaryDirectory(prefix="neon-vc-") as run_dir:
        if cfg:
            Path(run_dir, "neon-prototype-options.cfg").write_text("\n".join(cfg) + "\n")
        # Options, savegame and stats go to the run dir, never the
        # player's ~/.local/share/neon-arena/ (src/user_paths.h).
        env = {**env, "NEON_DATA_DIR": run_dir}
        cmd = ["xvfb-run", "-a", "-n", str(next(DISPLAYS)), "-s", "-screen 0 1280x720x24", str(binary), *args,
               "--screenshot", str(png), "--screenshot-frame", str(frame)]
        try:
            p = subprocess.run(cmd, cwd=run_dir, env=env, capture_output=True, text=True, timeout=180)
            log = p.stdout + p.stderr
        except subprocess.TimeoutExpired:
            log = "timeout"
    (out_dir / f"{name}.log").write_text(log)
    return png if png.exists() and "saved" in log else None


def luminance(img, box):
    from PIL import ImageStat
    return ImageStat.Stat(img.convert("L").crop(box)).mean[0]


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--binary", default=str(PROTO / "build" / "neon-arena"))
    ap.add_argument("--out", default=str(PROTO / "build" / "visual-check"))
    ap.add_argument("--only", help="comma-separated scene names")
    cores = os.cpu_count() or 4
    ap.add_argument("--jobs", type=int, default=max(1, min(6, cores // 4)), help="scenes at a time")
    args = ap.parse_args(argv)

    try:
        from PIL import Image, ImageChops, ImageDraw, ImageStat
    except ImportError:
        print("visual_check: needs Pillow (python3-pil)", file=sys.stderr)
        return 2
    if not shutil.which("xvfb-run"):
        print("visual_check: needs xvfb-run", file=sys.stderr)
        return 2
    binary = Path(args.binary).resolve()  # the scenes run in a temp dir
    if not binary.exists():
        print(f"visual_check: no binary at {binary} (build first)", file=sys.stderr)
        return 2
    out_dir = Path(args.out).resolve()  # the game runs in a temp dir: no relative paths
    out_dir.mkdir(parents=True, exist_ok=True)
    env = sdl_env()
    jobs = max(1, args.jobs)
    if jobs > 1:
        # The software renderer takes every core for each scene otherwise.
        env.setdefault("LP_NUM_THREADS", str(max(1, min(16, cores // jobs))))
    have_maps = oa_maps_available()
    only = set(args.only.split(",")) if args.only else None

    pool = ThreadPoolExecutor(jobs)
    runs, idle = {}, {}
    for name, gargs, cfg, needs_maps in SCENES:
        if (only and name not in only) or (needs_maps and not have_maps):
            continue
        runs[name] = pool.submit(run_scene, binary, name, gargs, cfg, out_dir, env, SCENE_FRAME.get(name, FRAME))
    for page in [] if only else IDLE_PAGES:
        name = "idle" + page.replace("--", "_").replace("-", "_")
        idle[name] = pool.submit(run_scene, binary, name, [page], None, out_dir, env, IDLE_FRAME)

    shots, failures = {}, []
    for name, _, _, needs_maps in SCENES:
        if only and name not in only:
            continue
        if needs_maps and not have_maps:
            print(f"  skip  {name} (no OpenArena pk3s)")
            continue
        png = runs[name].result()
        if not png:
            failures.append(f"{name}: no screenshot (see {out_dir / (name + '.log')})")
            print(f"  FAIL  {name}: no screenshot")
            continue
        img = Image.open(png).convert("RGB")
        sd = ImageStat.Stat(img.convert("L")).stddev[0]
        if sd < 5.0:
            failures.append(f"{name}: blank frame (stddev {sd:.1f})")
            print(f"  FAIL  {name}: blank frame")
            continue
        shots[name] = img
        print(f"  ok    {name}")

    # Look checks: brightness of the central band (no HUD, no viewmodel).
    def band(img):
        w, h = img.size
        return luminance(img, (int(w * 0.25), int(h * 0.2), int(w * 0.6), int(h * 0.7)))

    if {"ghost", "look_down", "look_up"} <= shots.keys():
        base, down, up = band(shots["ghost"]), band(shots["look_down"]), band(shots["look_up"])
        print(f"  look: center brightness up {up:.1f} < ahead {base:.1f} < down {down:.1f}")
        if not (down > base + 3 and up < base - 3):
            failures.append(f"look: expected up < ahead < down, got {up:.1f} / {base:.1f} / {down:.1f}"
                            " (inverted or dead mouse pitch?)")
    if {"ghost", "look_right"} <= shots.keys():
        diff = ImageStat.Stat(ImageChops.difference(shots["ghost"], shots["look_right"]).convert("L")).mean[0]
        if diff < 3.0:
            failures.append(f"look_right: frame barely changed (mean diff {diff:.1f})")

    for name, run in idle.items():
        png = run.result()
        log = (out_dir / f"{name}.log").read_text()
        if not png or "Wave 1:" in log or "WaveStats:" in log:
            failures.append(f"{name}: " + ("a wave started behind the page" if png else "no screenshot"))
            print(f"  FAIL  {name}")
        else:
            print(f"  ok    {name}")

    # Contact sheet: 3 columns, half size, labelled.
    if shots:
        tw, th, cols = 640, 360, 3
        rows = (len(shots) + cols - 1) // cols
        sheet = Image.new("RGB", (tw * cols, (th + 24) * rows), (16, 16, 24))
        draw = ImageDraw.Draw(sheet)
        for i, (name, img) in enumerate(shots.items()):
            x, y = (i % cols) * tw, (i // cols) * (th + 24)
            draw.text((x + 8, y + 6), name, fill=(120, 255, 230))
            sheet.paste(img.resize((tw, th)), (x, y + 24))
        sheet_path = out_dir / "contact.png"
        sheet.save(sheet_path)
        print(f"\ncontact sheet: {sheet_path}")

    if failures:
        print("\nFAILED:")
        for f in failures:
            print(f"  - {f}")
        return 1
    print("all visual checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
