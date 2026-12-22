#!/usr/bin/env python3
"""
settle_check.py - does a reading right after a channel change differ from later readings on the same channel?
Record with:  python logger.py --port P --label settle --seconds 60 --reps 4 --out ../data/settle.csv
Then:         python settle_check.py ../data/settle.csv
If rep 1..4 means are similar, the radio settles fast enough and sweep readings are trustworthy.
"""
import sys, pandas as pd
d = pd.read_csv(sys.argv[1])
d["rep"] = d.groupby(["round", "channel"]).cumcount() + 1
d = d[d.groupby(["round", "channel"])["rep"].transform("max") >= 4]
t = d.groupby("rep")["level"].agg(["mean", "std", "count"]).round(2)
print(t)
first, last = t.loc[1, "mean"], t.loc[t.index.max(), "mean"]
print(f"first-scan mean {first} vs last-scan mean {last}: difference {abs(first-last):.2f} levels")
