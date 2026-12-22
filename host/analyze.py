#!/usr/bin/env python3
"""
analyze.py - compare three channel-selection methods on recorded ED sweeps.

For every decision time t in a run:
  * a method may look ONLY at readings in (t-H, t]          (no peeking at the future)
  * it picks one channel (11..26)
  * the pick is scored on readings of that channel in (t, t+F]
      busy  = fraction of readings with level > threshold   (lower is better)
      level = mean ED level                                  (lower is better)
Methods
  single   lowest latest reading            (random tie-break)
  average  lowest mean over the history window
  busy     lowest busy fraction in the history window (tie -> lower mean)
References (not methods): random (mean over all channels), oracle (best channel in hindsight).
Threshold: --threshold, or percentile of the baseline label (default label 'off') + margin.

Usage
  python analyze.py ../data/*.csv --out ../results
  python analyze.py ../data/fake/*.csv --out ../results_fake      (synthetic test)
"""
import argparse, glob, os, random
import numpy as np, pandas as pd
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

CH = list(range(11, 27))
METHODS = ["single", "average", "busy"]


def load(paths):
    runs = []
    for p in paths:
        df = pd.read_csv(p)
        if df.empty:
            continue
        t = df["host_s"].astype(float)
        df = df.assign(t=t - t.min())
        runs.append((os.path.splitext(os.path.basename(p))[0], str(df["label"].iloc[0]), df))
    return runs


def series(df):
    return {c: (g["t"].to_numpy(), g["level"].to_numpy(float)) for c, g in df.groupby("channel")}


def window(s, c, lo, hi):
    if c not in s:
        return np.array([])
    t, v = s[c]
    return v[(t > lo) & (t <= hi)]


def busy_frac(v, thr):
    return float(np.mean(v > thr)) if len(v) else np.nan


def pick(method, s, t, H, thr, rng):
    stats = {}
    for c in CH:
        v = window(s, c, t - H, t)
        if len(v) < 2:
            return None
        stats[c] = (v[-1], v.mean(), busy_frac(v, thr))
    if method == "single":
        key = lambda c: (stats[c][0],)
    elif method == "average":
        key = lambda c: (stats[c][1],)
    else:
        key = lambda c: (stats[c][2], stats[c][1])
    best = min(key(c) for c in CH)
    return rng.choice([c for c in CH if key(c) == best])


def evaluate(runs, H, F, step, thr, seed):
    rows = []
    for name, label, df in runs:
        s, rng = series(df), random.Random(seed)
        T, prev = df["t"].max(), {}
        t = H
        while t + F <= T:
            fut = {c: window(s, c, t, t + F) for c in CH}
            if all(len(fut[c]) >= 3 for c in CH):
                bf = {c: busy_frac(fut[c], thr) for c in CH}
                mv = {c: fut[c].mean() for c in CH}
                for m in METHODS:
                    c = pick(m, s, t, H, thr, rng)
                    if c is None:
                        continue
                    rows.append(dict(run=name, label=label, method=m, t=t, channel=c,
                                     busy=bf[c], level=mv[c], switched=int(prev.get(m, c) != c)))
                    prev[m] = c
                rows.append(dict(run=name, label=label, method="random", t=t, channel=0,
                                 busy=np.mean(list(bf.values())), level=np.mean(list(mv.values())), switched=0))
                bo = min(CH, key=lambda c: (bf[c], mv[c]))
                rows.append(dict(run=name, label=label, method="oracle", t=t, channel=bo,
                                 busy=bf[bo], level=mv[bo], switched=0))
            t += step
    return pd.DataFrame(rows)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("files", nargs="+")
    ap.add_argument("--out", default="../results")
    ap.add_argument("--history", type=float, default=10, help="H seconds")
    ap.add_argument("--future", type=float, default=30, help="F seconds")
    ap.add_argument("--step", type=float, default=5, help="decision interval, seconds")
    ap.add_argument("--threshold", type=float, help="busy threshold (ED level)")
    ap.add_argument("--baseline", default="off", help="label used to derive the threshold")
    ap.add_argument("--percentile", type=float, default=95)
    ap.add_argument("--margin", type=float, default=3)
    ap.add_argument("--seed", type=int, default=1)
    a = ap.parse_args()

    paths = [p for pat in a.files for p in glob.glob(pat)]
    runs = load(paths)
    if not runs:
        raise SystemExit("no data")
    os.makedirs(a.out, exist_ok=True)

    if a.threshold is None:
        base = pd.concat([d["level"] for _, l, d in runs if l == a.baseline])
        if base.empty:
            raise SystemExit(f"no '{a.baseline}' runs to set the threshold; pass --threshold")
        thr = float(np.percentile(base, a.percentile) + a.margin)
    else:
        thr = a.threshold
    print(f"busy threshold = {thr:.1f} (ED level), H={a.history}s F={a.future}s step={a.step}s")

    res = evaluate(runs, a.history, a.future, a.step, thr, a.seed)
    if res.empty:
        raise SystemExit("not enough data: record longer runs (>= history + future seconds)")
    res.to_csv(os.path.join(a.out, "decisions.csv"), index=False)

    per_run = res.groupby(["label", "run", "method"])[["busy", "level", "switched"]].mean().reset_index()
    per_run.to_csv(os.path.join(a.out, "per_run.csv"), index=False)
    summ = per_run.groupby(["label", "method"]).agg(
        busy_mean=("busy", "mean"), busy_std=("busy", "std"),
        level_mean=("level", "mean"), switch_rate=("switched", "mean"),
        runs=("run", "nunique")).reset_index()
    summ.to_csv(os.path.join(a.out, "summary.csv"), index=False)

    order = ["single", "average", "busy", "random", "oracle"]
    labels = sorted(summ["label"].unique(), key=lambda x: ["off", "idle", "download"].index(x) if x in ("off", "idle", "download") else 9)
    with open(os.path.join(a.out, "summary.md"), "w") as f:
        f.write(f"Busy-time of the chosen channel over the next {a.future:.0f} s (lower is better), "
                f"threshold ED level {thr:.1f}; mean +/- std over runs\n\n")
        f.write("| Method | " + " | ".join(labels) + " |\n|---|" + "---|" * len(labels) + "\n")
        for m in order:
            cells = []
            for l in labels:
                r = summ[(summ.label == l) & (summ.method == m)]
                cells.append("-" if r.empty else f"{100*r.busy_mean.iloc[0]:.1f}% +/- {100*np.nan_to_num(r.busy_std.iloc[0]):.1f}")
            f.write(f"| {m} | " + " | ".join(cells) + " |\n")
        f.write("\nChannel-switch rate (fraction of decisions that changed channel):\n\n")
        f.write("| Method | " + " | ".join(labels) + " |\n|---|" + "---|" * len(labels) + "\n")
        for m in METHODS:
            f.write(f"| {m} | " + " | ".join(
                f"{summ[(summ.label==l)&(summ.method==m)].switch_rate.iloc[0]:.2f}" if not summ[(summ.label==l)&(summ.method==m)].empty else "-"
                for l in labels) + " |\n")
    print(open(os.path.join(a.out, "summary.md")).read())

    # figure 1: methods x conditions
    fig, ax = plt.subplots(figsize=(8, 4.5))
    wdt = 0.8 / len(order)
    for i, m in enumerate(order):
        vals = [summ[(summ.label == l) & (summ.method == m)] for l in labels]
        y = [100 * v.busy_mean.iloc[0] if len(v) else 0 for v in vals]
        e = [100 * np.nan_to_num(v.busy_std.iloc[0]) if len(v) else 0 for v in vals]
        ax.bar(np.arange(len(labels)) + i * wdt, y, wdt, yerr=e, capsize=2, label=m,
               hatch="//" if m in ("random", "oracle") else None)
    ax.set_xticks(np.arange(len(labels)) + wdt * (len(order) - 1) / 2); ax.set_xticklabels(labels)
    ax.set_ylabel(f"chosen channel busy time, next {a.future:.0f} s (%)")
    ax.set_title("Channel-selection methods (lower is better)"); ax.legend()
    fig.tight_layout(); fig.savefig(os.path.join(a.out, "fig_methods.png"), dpi=150); plt.close(fig)

    # figure 2: mean level per channel per condition
    fig, ax = plt.subplots(figsize=(8, 4))
    for l in labels:
        parts = [d for _, lab, d in runs if lab == l]
        m = pd.concat(parts).groupby("channel")["level"].mean().reindex(CH)
        ax.plot(CH, m.values, marker="o", label=l)
    ax.axhline(thr, ls="--", c="gray", lw=1, label="busy threshold")
    ax.set_xlabel("IEEE 802.15.4 channel"); ax.set_ylabel("mean ED level"); ax.set_xticks(CH)
    ax.legend(); ax.set_title("Mean energy per channel"); fig.tight_layout()
    fig.savefig(os.path.join(a.out, "fig_channels.png"), dpi=150); plt.close(fig)

    # figure 3: heatmap of first run of each label
    seen = set()
    for name, l, d in runs:
        if l in seen:
            continue
        seen.add(l)
        d = d.assign(tb=(d["t"] // 1).astype(int))
        pv = d.pivot_table(index="channel", columns="tb", values="level", aggfunc="mean").reindex(CH)
        fig, ax = plt.subplots(figsize=(9, 3.5))
        im = ax.imshow(pv.values, aspect="auto", origin="lower", cmap="viridis",
                       extent=[0, pv.shape[1], 10.5, 26.5])
        ax.set_xlabel("time (s)"); ax.set_ylabel("channel"); ax.set_title(f"ED level heatmap - {l} ({name})")
        fig.colorbar(im, label="ED level"); fig.tight_layout()
        fig.savefig(os.path.join(a.out, f"fig_heatmap_{l}.png"), dpi=150); plt.close(fig)
    print("saved figures and tables in", a.out)


if __name__ == "__main__":
    main()
