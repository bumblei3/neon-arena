#!/usr/bin/env python3
"""Rebalance the build-mod CI test chunks by measured test durations.

Each CI chunk runs `run_suite.sh --parallel 4 --test "<list>"`: the runner
starts the tests in list order and refills whichever slot frees up first.
A chunk therefore takes about as long as that 4-slot schedule, and the
whole matrix as long as its slowest chunk. This tool assigns tests to
chunks so the slowest simulated chunk is as short as possible
(longest-first greedy), and orders each chunk longest-first.

Durations come from suite output lines like
    TEST 42: PASS (parallel, 37s)
in one or more logs (a local full run, or CI chunk logs from
`gh run download <id> -p 'test-logs-chunk-*'`). They are stored in
tests/test_durations.txt so the split is reproducible; tests without a
measurement fall back to their dispatch timeout.

Usage:
  python3 tests/balance_chunks.py                      # show current vs. balanced
  python3 tests/balance_chunks.py --from LOG [LOG...]  # update test_durations.txt
  python3 tests/balance_chunks.py --write              # rewrite build-mod.yml
"""
import argparse
import heapq
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SUITE = ROOT / "tests" / "run_suite.sh"
WORKFLOW = ROOT.parent / ".github" / "workflows" / "build-mod.yml"
DURATIONS = ROOT / "tests" / "test_durations.txt"
SLOTS = 4
DUR_RE = re.compile(r"TEST (\w+): (?:PASS|FAIL) \(parallel, (\d+)s")
CHUNK_RE = re.compile(r'(- chunk_id: (\d+)\n\s+chunk_tests: ")([^"]*)(")')


def all_tests(suite_text):
    m = re.search(r'^ALL_TESTS="([^"]+)"', suite_text, re.M)
    if not m:
        sys.exit("ALL_TESTS not found in run_suite.sh")
    return m.group(1).split()


def dispatch_timeouts(suite_text):
    """Timeout per test from `N) run_test N "name" TIMEOUT ...` lines."""
    return {m.group(1): int(m.group(2)) for m in
            re.finditer(r'^\s+(\w+)\) run_test \w+ "[^"]*" (\d+)', suite_text, re.M)}


def read_durations(path):
    durs = {}
    if path.exists():
        for line in path.read_text(encoding="utf-8").splitlines():
            line = line.split("#", 1)[0].split()
            if len(line) == 2:
                durs[line[0]] = int(line[1])
    return durs


def parse_logs(paths):
    """Max duration seen per test (CI and local runs both count)."""
    durs = {}
    for p in paths:
        for m in DUR_RE.finditer(Path(p).read_text(encoding="utf-8", errors="replace")):
            durs[m.group(1)] = max(durs.get(m.group(1), 0), int(m.group(2)))
    return durs


def schedule(durs, order):
    """Makespan of `order` on SLOTS slots, refilling the first free slot."""
    slots = [0] * SLOTS
    for t in order:
        heapq.heapreplace(slots, slots[0] + durs[t])
    return max(slots)


def balance(tests, durs, nchunks):
    """Longest-first: each test goes to the chunk whose schedule grows least."""
    chunks = [[] for _ in range(nchunks)]
    for t in sorted(tests, key=lambda t: (-durs[t], t)):
        best = min(range(nchunks),
                   key=lambda i: (schedule(durs, chunks[i] + [t]), len(chunks[i]), i))
        chunks[best].append(t)
    return chunks


def report(label, chunks, durs):
    spans = [schedule(durs, c) for c in chunks]
    print(f"{label}: slowest chunk {max(spans)}s, fastest {min(spans)}s")
    for i, (c, s) in enumerate(zip(chunks, spans)):
        print(f"  chunk {i:2}: {s:4}s  {' '.join(c)}")
    return max(spans)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--from", dest="logs", nargs="+", metavar="LOG",
                    help="suite logs to read durations from; updates test_durations.txt")
    ap.add_argument("--write", action="store_true", help="rewrite the chunks in build-mod.yml")
    args = ap.parse_args()

    suite = SUITE.read_text(encoding="utf-8")
    tests = all_tests(suite)
    timeouts = dispatch_timeouts(suite)
    durs = read_durations(DURATIONS)
    if args.logs:
        new = parse_logs(args.logs)
        if not new:
            sys.exit("no 'TEST N: PASS (parallel, Ns)' lines in the given logs")
        durs.update(new)
        lines = ["# Measured wall time per test in seconds (run_suite.sh --parallel).",
                 "# Regenerate: python3 tests/balance_chunks.py --from <suite logs>"]
        lines += [f"{t} {durs[t]}" for t in sorted(durs, key=lambda t: (len(t), t))
                  if t in tests]
        DURATIONS.write_text("\n".join(lines) + "\n", encoding="utf-8")
        print(f"{len(new)} durations read, {DURATIONS.relative_to(ROOT)} updated")

    missing = [t for t in tests if t not in durs]
    for t in missing:
        durs[t] = timeouts.get(t, 60)
    if missing:
        print(f"no measurement for {len(missing)} test(s), using timeouts: {' '.join(missing)}")

    wf = WORKFLOW.read_text(encoding="utf-8")
    current = [m.group(3).split() for m in CHUNK_RE.finditer(wf)]
    for c in current:
        for t in c:
            durs.setdefault(t, timeouts.get(t, 60))
    before = report("current", current, durs)
    new_chunks = balance(tests, durs, len(current))
    after = report("balanced", new_chunks, durs)
    print(f"slowest chunk: {before}s -> {after}s (test time only; job setup adds ~10-20 s)")

    if args.write:
        it = iter(new_chunks)
        wf = CHUNK_RE.sub(lambda m: m.group(1) + " ".join(next(it)) + m.group(4), wf)
        WORKFLOW.write_text(wf, encoding="utf-8")
        print(f"{WORKFLOW.relative_to(ROOT)} updated")
    return 0


if __name__ == "__main__":
    sys.exit(main())
