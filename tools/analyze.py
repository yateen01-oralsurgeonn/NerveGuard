#!/usr/bin/env python3
"""Pool the per-run latency CSVs from tools/timing-study.sh and summarise them.
usage: analyze.py <dir-with-run_NN.csv> [more dirs...]
All numbers are QEMU emulator timings (guest-internal: packet arrival -> decision)."""
import csv, glob, os, sys

CUT_SEQ = 4444          # deterministic: the synthetic breach path crosses 2.0 mm here

def pct(sorted_vals, p):
    return sorted_vals[min(len(sorted_vals) - 1, int(len(sorted_vals) * p))]

def load(d):
    runs = []
    for f in sorted(glob.glob(os.path.join(d, "run_*.csv"))):
        lat, cut = [], None
        with open(f) as fh:
            for row in csv.DictReader(fh):
                us = float(row["latency_us"]); lat.append(us)
                if int(row["seq"]) == CUT_SEQ: cut = us
        if lat: runs.append((lat, cut))
    return runs

def report(d):
    runs = load(d)
    if not runs: print(d, ": no runs"); return
    pooled = sorted(x for lat, _ in runs for x in lat)
    cuts = sorted(c for _, c in runs if c is not None)
    run_max = sorted(max(lat) for lat, _ in runs)
    run_p99 = sorted(pct(sorted(lat), 0.99) for lat, _ in runs)
    n = len(pooled)
    over = lambda t: sum(1 for x in pooled if x > t)
    print("== %s : %d runs, %d packets pooled" % (os.path.basename(d.rstrip('/\\')), len(runs), n))
    print("  all packets (us):  p50=%.1f  p99=%.1f  p99.9=%.1f  p99.99=%.1f  max=%.1f" %
          (pct(pooled, .5), pct(pooled, .99), pct(pooled, .999), pct(pooled, .9999), pooled[-1]))
    print("  per-run p99 (us):  median=%.1f  worst run=%.1f" % (pct(run_p99, .5), run_p99[-1]))
    print("  per-run max (us):  median=%.1f  worst run=%.1f" % (pct(run_max, .5), run_max[-1]))
    print("  packets > 100 us: %d (%.3f%%)   > 1 ms: %d (%.3f%%)   > 20 ms (the 20,000 us target): %d" %
          (over(100), 100.0 * over(100) / n, over(1000), 100.0 * over(1000) / n, over(20000)))
    if cuts:
        print("  decision latency AT the cut-off packet (seq %d), us: min=%.1f median=%.1f p95=%.1f max=%.1f  (n=%d)" %
              (CUT_SEQ, cuts[0], pct(cuts, .5), pct(cuts, .95), cuts[-1], len(cuts)))
    else:
        print("  cut-off packet missing from every run")

if __name__ == "__main__":
    for d in sys.argv[1:]: report(d)
    print("NOTE: emulator timings (QNX guest on QEMU), not hardware.")
