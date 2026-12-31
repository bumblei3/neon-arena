#!/usr/bin/env python3
"""Summarize neon-wave-stats.log and estimate --accuracy for the sim.

The game appends one "WaveStats:" line per wave (src/sim/wave_stats.cpp):
shots and hits per weapon in three distance bands (near, mid, far) that
match the sim's aim model (PlaytestSimulator::hitChance in
src/playtest.cpp):

  aimed weapons (rail, plasma, sniper): p = A at <= 15 units, falling
      linearly to 0.6*A at 50 units and beyond
  lightning: does not aim in the game or the sim (locks onto bots in
      range), so it is not part of A

So the near-band hit rate of the aimed weapons estimates A directly,
and the far/near ratio checks the assumed falloff (model: 0.6).

It also appends one "ShopStats:" line per wave-clear shop visit
(src/sim/shop_stats.h): overclock offers, purchases, points left and
time spent. They are summarized at the end.

Usage: wave_stats.py [log] [--loadout arena|ghost] [--map NAME]

Default log: $NEON_DATA_DIR, else ~/.local/share/neon-arena/ (where the
game writes it, src/user_paths.h), else the working directory.
"""
import argparse
import os
import sys
from collections import Counter
from pathlib import Path


def default_log():
    name = "neon-wave-stats.log"
    if os.environ.get("NEON_DATA_DIR"):
        return str(Path(os.environ["NEON_DATA_DIR"], name))
    xdg = os.environ.get("XDG_DATA_HOME") or str(Path.home() / ".local/share")
    user = Path(xdg, "neon-arena", name)
    return str(user) if user.exists() else name

FALLOFF_MIN = 0.6           # PlaytestSimulator::kAimFalloffMin
MIN_SHOTS = 30              # below this, a rate is only a hint
AIMED = ("rail", "plasma", "sniper")
WEAPONS = AIMED + ("lg",)
BANDS = ("near", "mid", "far")


def parse_line(line):
    if not line.startswith("WaveStats:"):
        return None
    rec = {}
    for tok in line.split()[1:]:
        if "=" not in tok:
            continue
        k, v = tok.split("=", 1)
        if k.endswith("_shots") or k.endswith("_hits"):
            rec[k] = [int(x) for x in v.split(",")]
        elif k in ("wave", "kills", "downs", "resumed", "kills_noshot", "stakes"):
            rec[k] = int(v)
        elif k in ("time", "dmg_taken", "dmg_fall", "dmg_oc", "hp_start", "hp_max"):
            rec[k] = float(v)
        else:
            rec[k] = v
    return rec


def parse_shop(line):
    if not line.startswith("ShopStats:"):
        return None
    rec = {}
    for tok in line.split()[1:]:
        if "=" in tok:
            k, v = tok.split("=", 1)
            rec[k] = v
    for k in ("wave", "points", "left"):
        rec[k] = int(rec.get(k, 0))
    rec["time"] = float(rec.get("time", 0))
    rec["bought"] = [] if rec.get("bought", "-") == "-" else rec["bought"].split(",")
    rec["offers"] = [o for o in rec.get("offers", "-|-").split("|") if o != "-"]
    return rec


def tally(names):
    """"A 3, B 1": each name once with its count, most frequent first."""
    return ", ".join(f"{n} {c}" for n, c in Counter(names).most_common())


def print_shop(shops):
    print(f"\nshop visits: {len(shops)}")
    if not shops:
        print("  none logged yet (logged since 2026-12-11)")
        return
    offered = sum(1 for r in shops if r["offers"])
    oc = [b[3:] for r in shops for b in r["bought"] if b.startswith("oc:")]
    sinks = [b for r in shops for b in r["bought"] if b in ("heal", "reroll", "stakes") or b.startswith("drop:")]
    paths = [b[5:] for r in shops for b in r["bought"] if b.startswith("spec:")]
    masters = [b[7:] for r in shops for b in r["bought"] if b.startswith("master:")]
    base = [b for r in shops for b in r["bought"] if not b.startswith(("oc:", "spec:", "master:")) and b not in sinks]
    print(f"  overclocks offered in {offered} visits, bought {len(oc)}" + (f": {tally(oc)}" if oc else ""))
    counts = {b: base.count(b) for b in sorted(set(base))}
    print("  base upgrades bought: " + (", ".join(f"{k} {v}" for k, v in counts.items()) or "none"))
    if paths:
        print("  weapon path levels: " + ", ".join(f"{p} {paths.count(p)}" for p in sorted(set(paths))))
    if masters:
        print(f"  masterpieces: {tally(masters)}")
    if sinks:
        print(f"  point sinks: heal {sinks.count('heal')}, new offers {sinks.count('reroll')}, "
              f"stakes {sinks.count('stakes')}")
        drops = [b[5:] for b in sinks if b.startswith("drop:")]
        if drops:
            print(f"  overclocks dropped: {tally(drops)}")
    unspent = sum(1 for r in shops if r["left"] > 0)
    print(f"  visits that left points unspent: {unspent}; average time in the shop {sum(r['time'] for r in shops) / len(shops):.1f} s")


def pct(h, s):
    return f"{100.0 * h / s:5.1f}%" if s else "    -"


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("log", nargs="?", default=default_log())
    ap.add_argument("--loadout", choices=("arena", "ghost"))
    ap.add_argument("--map")
    ap.add_argument("--difficulty", choices=("easy", "normal", "hard"),
                    help="only waves played at this difficulty (lines without one are easy)")
    args = ap.parse_args(argv)

    try:
        with open(args.log, encoding="utf-8") as f:
            lines = [l.strip() for l in f]
        recs = [r for r in map(parse_line, lines) if r]
        shops = [r for r in map(parse_shop, lines) if r]
    except OSError as e:
        print(f"cannot read {args.log}: {e}", file=sys.stderr)
        return 1
    if args.loadout:
        recs = [r for r in recs if r.get("loadout") == args.loadout]
        shops = [r for r in shops if r.get("loadout") == args.loadout]
    if args.map:
        recs = [r for r in recs if r.get("map") == args.map]
    if args.difficulty:
        recs = [r for r in recs if r.get("difficulty", "easy") == args.difficulty]
    if not recs:
        print("no WaveStats lines (play a few waves first)")
        return 1

    print(f"{len(recs)} waves from {args.log}\n")
    print("wave result   loadout map          time  kills noshot downs  dmg  " + "  ".join(f"{w:>6}" for w in WEAPONS)
          + "  specials")
    for r in recs:
        rates = []
        for w in WEAPONS:
            s, h = sum(r.get(w + "_shots", [0])), sum(r.get(w + "_hits", [0]))
            rates.append(pct(h, s).rjust(6))
        print(f"{r.get('wave', 0):4} {r.get('result', '?'):8} {r.get('loadout', '?'):7} "
              f"{r.get('map', '?')[:12]:12} {r.get('time', 0):5.0f} {r.get('kills', 0):6} "
              f"{r.get('kills_noshot', 0):6} {r.get('downs', 0):5} {r.get('dmg_taken', 0):4.0f}  " + "  ".join(rates)
              + "  " + r.get("specials", "")
              + (f" [daily {r['daily']}]" if r.get("daily") else "")
              + (f" [stakes {r['stakes']}]" if r.get("stakes") else "")
              + (f" [falls {r['dmg_fall']:.0f}]" if r.get("dmg_fall") else "")
              + (f" [overclocks {r['dmg_oc']:.0f}]" if r.get("dmg_oc") else "")
              + (f" [start {r['hp_start']:.0f}/{r.get('hp_max', 0):.0f} hp]" if "hp_start" in r else ""))

    tot = {w: ([0, 0, 0], [0, 0, 0]) for w in WEAPONS}
    for r in recs:
        for w in WEAPONS:
            for i in range(3):
                tot[w][0][i] += r.get(w + "_shots", [0, 0, 0])[i]
                tot[w][1][i] += r.get(w + "_hits", [0, 0, 0])[i]

    print("\nhit rate by distance band (hits/shots)")
    print("weapon     " + "".join(f"{b:>16}" for b in BANDS))
    for w in WEAPONS:
        s, h = tot[w]
        if not sum(s):
            continue
        print(f"{w:10} " + "".join(f"{pct(h[i], s[i])} {h[i]:4}/{s[i]:<4}".rjust(16) for i in range(3)))

    # Calibration: pooled aimed weapons.
    s = [sum(tot[w][0][i] for w in AIMED) for i in range(3)]
    h = [sum(tot[w][1][i] for w in AIMED) for i in range(3)]
    print("\ncalibration for the sim (--accuracy A)")
    if s[0]:
        a = h[0] / s[0]
        note = "" if s[0] >= MIN_SHOTS else f"  (only {s[0]} near shots, need >= {MIN_SHOTS})"
        print(f"  A from aimed near-band hit rate: {a:.2f}{note}")
        if s[2] and a > 0:
            ratio = (h[2] / s[2]) / a
            note = "" if s[2] >= MIN_SHOTS else f"  (only {s[2]} far shots)"
            print(f"  far/near ratio: {ratio:.2f} (model assumes {FALLOFF_MIN}){note}")
        loadouts = sorted({r.get("loadout") for r in recs})
        if len(loadouts) > 1:
            print("  mixed loadouts: filter with --loadout arena|ghost for a per-loadout A")
        elif s[0] < MIN_SHOTS:
            print("  not enough data for a sim run yet: play more waves")
        else:
            ghost = " --ghost" if loadouts == ["ghost"] else ""
            print(f"  sim: ./neon-arena --playtest 50{ghost} --accuracy {max(0.05, min(1.0, a)):.2f}")
    else:
        print("  no aimed shots near a bot yet")
    ls = sum(tot["lg"][0])
    if ls:
        print("  lightning is left out: the beam locks onto any bot in range, so its rate measures")
        print("  how often a bot was in range, not aim")
    if not args.map:  # shop lines carry no map
        print_shop(shops)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
