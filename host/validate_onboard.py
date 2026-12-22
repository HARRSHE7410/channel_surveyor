#!/usr/bin/env python3
"""
validate_onboard.py - check the BOARD's channel picks against a PC re-computation of the same data.
Rule (identical to the firmware): window = last 5 sweeps, ties -> lowest channel.
  single = lowest latest reading, avg = lowest sum, busy = fewest readings > thr (tie: lowest sum)
Usage: python validate_onboard.py ../data/val_run1.csv --thr 30
(needs the matching *_sel.csv written by logger.py)
"""
import argparse, sys
import pandas as pd

H = 5
def main():
    ap = argparse.ArgumentParser(); ap.add_argument("csv"); ap.add_argument("--thr", type=int, default=30)
    a = ap.parse_args()
    ed = pd.read_csv(a.csv); sel = pd.read_csv(a.csv[:-4] + "_sel.csv")
    ed = ed.drop_duplicates(["round", "channel"], keep="last")          # last rep per round
    tab = ed.pivot(index="round", columns="channel", values="level")
    ok = {"single": 0, "avg": 0, "busy": 0}; n = 0; skipped = 0
    for _, r in sel.iterrows():
        rd = int(r["round"]); win = tab.loc[rd - H + 1: rd]
        if len(win) < H or win.isna().any().any():
            skipped += 1; continue
        n += 1
        latest = win.loc[rd]; ssum = win.sum()
        busy = (win > a.thr).sum()
        pick = {"single": int(min(latest.index, key=lambda c: (latest[c], c))),
                "avg":    int(min(ssum.index,  key=lambda c: (ssum[c], c))),
                "busy":   int(min(busy.index,  key=lambda c: (busy[c], ssum[c], c)))}
        for k in ok: ok[k] += int(pick[k] == int(r[k]))
    if n == 0: sys.exit("nothing to compare (record >= 8 sweeps)")
    print(f"compared {n} on-board selections ({skipped} skipped, incomplete data)")
    for k in ok: print(f"  {k:6s}: {ok[k]}/{n} match ({100*ok[k]/n:.1f}%)")
    print("PASS" if all(v == n for v in ok.values()) else "MISMATCH - send me this output")
if __name__ == "__main__":
    main()
