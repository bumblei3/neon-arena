#!/usr/bin/env python3
"""Ghost kit balance report from games.log.

The mod logs one "GhostStats:" line per human Ghost at every wave end
(cleared / failed / victory), see g_ghost.c. This tool aggregates them per
kit (Infiltrator / Saboteur / Spectre), optionally per wave range, into the
numbers a balance decision needs:

  - waves played, failed waves, deaths per wave, average wave time
  - rail accuracy, ambush (2x) shots and their hit rate
  - cloak uptime, average / minimum energy, time at max energy (wasted
    regen), ability presses refused for energy
  - casts and energy spent per ability, lockdown hit rate, EMP stuns per cast
  - why cloaks broke (manual, shot, damage, drain, detector, ability)
  - detector reveals per wave

Usage:
  python3 ghost-stats.py                     # ~/.openarena/neonarena/games.log
  python3 ghost-stats.py --log PATH
  python3 ghost-stats.py --waves 8-20        # only waves 8..20 (detector era)
  python3 ghost-stats.py --json              # aggregated numbers as JSON
  python3 ghost-stats.py --selftest          # check the parser on sample data
"""
import argparse
import json
import os
import re
import sys

DEFAULT_LOG = os.path.expanduser("~/.openarena/neonarena/games.log")
KITS = {0: "INFILTRATOR", 1: "SABOTEUR", 2: "SPECTRE"}
ABILITIES = ("cloak", "emp", "lock", "nuke", "scan")
BREAKS = ("manual", "shot", "dmg", "drain", "det", "abil", "other")
LINE_RE = re.compile(r"GhostStats:\s+(.*)$")


def parse_line(text):
    """Parse the key=value part of a GhostStats line into a dict.

    Ability fields are "casts/spent" and become two ints (<ab>_casts,
    <ab>_spent); result stays a string; everything else is an int."""
    rec = {}
    for tok in text.split():
        if "=" not in tok:
            continue
        key, val = tok.split("=", 1)
        if key == "result":
            rec[key] = val
        elif key in ABILITIES:
            casts, spent = val.split("/", 1)
            rec[key + "_casts"] = int(casts)
            rec[key + "_spent"] = int(spent)
        else:
            rec[key] = int(val)
    return rec


# A record counts only when complete: a server killed mid-write leaves a
# truncated last line, which would otherwise enter the totals half-empty.
REQUIRED = ("wave", "result", "kit", "time", "shots", "hits") + \
    tuple(a + "_casts" for a in ABILITIES) + tuple("brk_" + b for b in BREAKS)


def read_records(lines):
    recs = []
    for line in lines:
        m = LINE_RE.search(line)
        if not m:
            continue
        try:
            rec = parse_line(m.group(1))
        except ValueError:
            continue
        if all(k in rec for k in REQUIRED):
            recs.append(rec)
    return recs


def _ratio(a, b):
    return a / b if b else None


def aggregate(recs):
    """Per-kit totals and derived rates. Times in the log are tenths of s."""
    out = {}
    for kit in sorted({r.get("kit", 0) for r in recs}):
        rs = [r for r in recs if r.get("kit", 0) == kit]
        n = len(rs)
        tot = lambda k: sum(r.get(k, 0) for r in rs)  # noqa: E731
        time_s = tot("time") / 10.0
        lock_tries = tot("lock_hits") + tot("lock_miss")
        brk_total = sum(tot("brk_" + b) for b in BREAKS)
        out[KITS.get(kit, "KIT%d" % kit)] = {
            "waves": n,
            "failed": sum(1 for r in rs if r.get("result") == "failed"),
            "deaths_per_wave": _ratio(tot("deaths"), n),
            "wave_time_s": _ratio(time_s, n),
            "kills_per_min": _ratio(tot("kills"), time_s / 60.0),
            "accuracy": _ratio(tot("hits"), tot("shots")),
            "ambush_per_wave": _ratio(tot("ambush"), n),
            "ambush_hit_rate": _ratio(tot("ambush_hits"), tot("ambush")),
            "cloak_uptime": _ratio(tot("t_cloak") / 10.0, time_s),
            "energy_avg": _ratio(sum(r.get("e_avg", 0) * r.get("time", 0) for r in rs), tot("time")),
            "energy_min_avg": _ratio(tot("e_min"), n),
            "capped_share": _ratio(tot("t_cap") / 10.0, time_s),
            "noenergy_per_wave": _ratio(tot("noenergy"), n),
            "casts_per_wave": {a: _ratio(tot(a + "_casts"), n) for a in ABILITIES},
            "spent_per_min": {a: _ratio(tot(a + "_spent"), time_s / 60.0) for a in ABILITIES},
            "lock_hit_rate": _ratio(tot("lock_hits"), lock_tries),
            "emp_stuns_per_cast": _ratio(tot("emp_stuns"), tot("emp_casts")),
            "cloak_breaks": {b: _ratio(tot("brk_" + b), brk_total) for b in BREAKS},
            "reveals_per_wave": _ratio(tot("reveals"), n),
        }
    return out


def _fmt(v, kind="f"):
    if v is None:
        return "-"
    if kind == "%":
        return "%d%%" % round(v * 100)
    return "%.1f" % v


def print_report(agg, waves_label):
    if not agg:
        print("No GhostStats lines found%s. Play a Ghost round first "
              "(g_neonwave_ghost 1); the mod logs one line per wave." % waves_label)
        return
    kits = list(agg)
    rows = [
        ("waves played", "waves", "i"),
        ("failed waves", "failed", "i"),
        ("deaths / wave", "deaths_per_wave", "f"),
        ("wave time (s)", "wave_time_s", "f"),
        ("kills / min", "kills_per_min", "f"),
        ("rail accuracy", "accuracy", "%"),
        ("ambush shots / wave", "ambush_per_wave", "f"),
        ("ambush hit rate", "ambush_hit_rate", "%"),
        ("cloak uptime", "cloak_uptime", "%"),
        ("energy avg", "energy_avg", "f"),
        ("energy min (avg)", "energy_min_avg", "f"),
        ("time at max energy", "capped_share", "%"),
        ("no-energy presses / wave", "noenergy_per_wave", "f"),
        ("lockdown hit rate", "lock_hit_rate", "%"),
        ("EMP stuns / cast", "emp_stuns_per_cast", "f"),
        ("detector reveals / wave", "reveals_per_wave", "f"),
    ]
    w = 26
    print("Ghost balance%s" % waves_label)
    print("".ljust(w) + "".join(k.rjust(13) for k in kits))
    for label, key, kind in rows:
        cells = []
        for k in kits:
            v = agg[k][key]
            cells.append((str(v) if kind == "i" else _fmt(v, kind)).rjust(13))
        print(label.ljust(w) + "".join(cells))
    print("\ncasts / wave  (energy spent / min)")
    for a in ABILITIES:
        cells = []
        for k in kits:
            c, s = agg[k]["casts_per_wave"][a], agg[k]["spent_per_min"][a]
            cells.append(("%s (%s)" % (_fmt(c), _fmt(s))).rjust(13))
        print(("  " + a).ljust(w) + "".join(cells))
    print("\ncloak breaks (share)")
    for b in BREAKS:
        print(("  " + b).ljust(w) + "".join(_fmt(agg[k]["cloak_breaks"][b], "%").rjust(13) for k in kits))


def parse_waves(spec):
    m = re.fullmatch(r"(\d+)(?:-(\d+))?", spec or "")
    if not m:
        raise argparse.ArgumentTypeError("waves must look like 8 or 8-20")
    lo = int(m.group(1))
    hi = int(m.group(2)) if m.group(2) else lo
    return lo, hi


SAMPLE = """\
  1:02 GhostWave: wave=1 result=cleared ghosts=1
  1:02 GhostStats: wave=1 result=cleared client=0 kit=0 time=600 t_cloak=300 t_cap=60 e_avg=50 e_min=10 kills=6 deaths=0 shots=10 hits=7 ambush=2 ambush_hits=1 emp_stuns=4 lock_hits=0 lock_miss=0 reveals=0 noenergy=1 cloak=2/80 emp=1/35 lock=0/0 nuke=0/0 scan=0/0 brk_manual=0 brk_shot=2 brk_dmg=0 brk_drain=0 brk_det=0 brk_abil=0 brk_other=0
  2:10 GhostStats: wave=8 result=failed client=0 kit=0 time=400 t_cloak=100 t_cap=0 e_avg=20 e_min=0 kills=2 deaths=1 shots=10 hits=3 ambush=0 ambush_hits=0 emp_stuns=0 lock_hits=1 lock_miss=1 reveals=2 noenergy=3 cloak=1/40 emp=0/0 lock=2/50 nuke=0/0 scan=0/0 brk_manual=0 brk_shot=0 brk_dmg=1 brk_drain=0 brk_det=2 brk_abil=1 brk_other=0
  3:00 GhostStats: wave=1 result=cleared client=0 kit=2 time=300 t_cloak=0 t_cap=0 e_avg=60 e_min=5 kills=3 deaths=0 shots=4 hits=2 ambush=0 ambush_hits=0 emp_stuns=0 lock_hits=0 lock_miss=0 reveals=0 noenergy=0 cloak=0/0 emp=0/0 lock=0/0 nuke=1/85 scan=2/60 brk_manual=0 brk_shot=0 brk_dmg=0 brk_drain=0 brk_det=0 brk_abil=0 brk_other=0
  3:01 GhostStats: wave=2 result=clea
"""


def selftest():
    recs = read_records(SAMPLE.splitlines())
    assert len(recs) == 3, recs  # the truncated line is skipped
    agg = aggregate(recs)
    inf, spe = agg["INFILTRATOR"], agg["SPECTRE"]
    assert inf["waves"] == 2 and inf["failed"] == 1
    assert inf["deaths_per_wave"] == 0.5
    assert inf["wave_time_s"] == 50.0                      # (60 + 40) / 2
    assert inf["accuracy"] == 0.5                          # 10 / 20
    assert abs(inf["cloak_uptime"] - 0.4) < 1e-9           # 40 s of 100 s
    assert inf["energy_avg"] == 38.0                       # (50*600 + 20*400) / 1000
    assert inf["lock_hit_rate"] == 0.5
    assert inf["emp_stuns_per_cast"] == 4.0
    assert inf["casts_per_wave"]["cloak"] == 1.5
    assert inf["cloak_breaks"]["det"] == 2 / 6
    assert spe["casts_per_wave"]["nuke"] == 1.0 and spe["cloak_uptime"] == 0.0
    assert spe["lock_hit_rate"] is None                    # never cast
    only8 = aggregate([r for r in recs if r["wave"] >= 8])
    assert list(only8) == ["INFILTRATOR"] and only8["INFILTRATOR"]["waves"] == 1
    print("ghost-stats selftest: OK")


def main():
    ap = argparse.ArgumentParser(description="Ghost kit balance report from games.log")
    ap.add_argument("--log", default=DEFAULT_LOG, help="games.log path")
    ap.add_argument("--waves", type=parse_waves, help="wave or range, e.g. 8-20")
    ap.add_argument("--json", action="store_true", help="print the aggregate as JSON")
    ap.add_argument("--selftest", action="store_true", help="check the parser on sample data")
    args = ap.parse_args()
    if args.selftest:
        selftest()
        return 0
    if not os.path.exists(args.log):
        print("games.log not found: %s" % args.log, file=sys.stderr)
        return 1
    with open(args.log, encoding="utf-8", errors="replace") as f:
        recs = read_records(f)
    label = ""
    if args.waves:
        lo, hi = args.waves
        recs = [r for r in recs if lo <= r.get("wave", 0) <= hi]
        label = " (waves %d-%d)" % (lo, hi)
    agg = aggregate(recs)
    if args.json:
        print(json.dumps(agg, indent=2))
    else:
        print_report(agg, label)
    return 0


if __name__ == "__main__":
    sys.exit(main())
