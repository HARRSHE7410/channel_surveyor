#!/usr/bin/env python3
"""
dashboard.py - live bar chart of channel energy + recommended channel.

  python dashboard.py --port COM5                 live from the board (starts the sweep itself)
  python dashboard.py --replay ../data/x.csv      replay a recorded run
  python dashboard.py --demo                      synthetic data, no board (TEST ONLY)
Bars: mean ED level over the last --window seconds. Red = busy-time above --busy-limit.
Green = recommended channel (lowest busy fraction, tie -> lowest mean).
"""
import argparse, collections, csv, re, threading, time
import numpy as np
import matplotlib
CH = list(range(11, 27))
RE_ED = re.compile(r"ED,(\d+),(\d+),(\d+),(\d+)")
RE_START = re.compile(r"SWEEP_START,(\d+),(\d+),(-?\d+)")


class Store:
    def __init__(self, window):
        self.w = window
        self.d = {c: collections.deque() for c in CH}
        self.lock = threading.Lock()
        self.now = 0.0

    def add(self, t, ch, lvl):
        with self.lock:
            if ch in self.d:
                self.d[ch].append((t, lvl)); self.now = max(self.now, t)
                while self.d[ch] and self.d[ch][0][0] < t - self.w:
                    self.d[ch].popleft()

    def stats(self, thr):
        with self.lock:
            out = {}
            for c in CH:
                v = np.array([x[1] for x in self.d[c]], float)
                out[c] = (v.mean(), float(np.mean(v > thr)), len(v)) if len(v) else (np.nan, np.nan, 0)
            return out


def source_serial(store, port, baud, dur):
    import serial
    ser = serial.Serial(port, baud, timeout=0.5)
    ser.write(b"sweepStop\r\n"); time.sleep(0.3); ser.reset_input_buffer()
    ser.write(f"sweep,{dur},0\r\n".encode())
    while True:
        m = RE_ED.search(ser.readline().decode("ascii", "ignore"))
        if m:
            ms, rnd, ch, lvl = map(int, m.groups()); store.add(ms / 1000, ch, lvl)


def source_replay(store, path, speed):
    rows = list(csv.DictReader(open(path)))
    t0 = time.time()
    for r in rows:
        t = float(r["fw_ms"]) / 1000 if r["fw_ms"] else float(r["host_s"])
        wait = (t / speed) - (time.time() - t0)
        if wait > 0: time.sleep(wait)
        store.add(t, int(r["channel"]), int(r["level"]))


def source_demo(store):
    rng = np.random.default_rng(0); t = 0.0; on = False; until = 0.0
    while True:
        for c in CH:
            if t > until: on = rng.random() < 0.6; until = t + rng.uniform(0.3, 2)
            v = rng.normal(8, 1.5) + (rng.uniform(25, 60) if on and 16 <= c <= 19 else 0)
            store.add(t, c, v); t += 0.08; time.sleep(0.02)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port"); ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--duration", type=int, default=2)
    ap.add_argument("--replay"); ap.add_argument("--speed", type=float, default=1.0)
    ap.add_argument("--demo", action="store_true")
    ap.add_argument("--window", type=float, default=10)
    ap.add_argument("--threshold", type=float, default=15, help="busy threshold (ED level)")
    ap.add_argument("--busy-limit", type=float, default=0.2)
    ap.add_argument("--save", help="save one frame as PNG after --frames updates and exit (headless test)")
    ap.add_argument("--frames", type=int, default=40)
    a = ap.parse_args()
    if a.save:
        matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.animation import FuncAnimation

    st = Store(a.window)
    if a.port: target = (source_serial, (st, a.port, a.baud, a.duration))
    elif a.replay: target = (source_replay, (st, a.replay, a.speed))
    elif a.demo: target = (source_demo, (st,))
    else: raise SystemExit("choose --port, --replay or --demo")
    threading.Thread(target=target[0], args=target[1], daemon=True).start()

    fig, ax = plt.subplots(figsize=(9, 4.5))
    bars = ax.bar(CH, [0] * len(CH))
    ax.set_xticks(CH); ax.set_xlabel("IEEE 802.15.4 channel"); ax.set_ylabel("mean ED level")
    ax.set_ylim(0, 80)
    thr_line = ax.axhline(a.threshold, ls="--", c="gray", lw=1)
    title = ax.set_title("waiting for data...")

    def update(_):
        s = st.stats(a.threshold)
        valid = [c for c in CH if s[c][2] > 0]
        if not valid: return
        best = min(valid, key=lambda c: (s[c][1], s[c][0]))
        top = max(80, np.nanmax([s[c][0] for c in valid]) * 1.2)
        ax.set_ylim(0, top)
        for b, c in zip(bars, CH):
            m, bf, n = s[c]
            b.set_height(0 if n == 0 else m)
            b.set_color("tab:green" if c == best else ("tab:red" if bf > a.busy_limit else "tab:blue"))
        title.set_text(f"recommended channel: {best}   (busy {100*s[best][1]:.0f}% of last {a.window:.0f}s)")

    ani = FuncAnimation(fig, update, interval=300, cache_frame_data=False,
                        frames=a.frames if a.save else None)
    if a.save:
        time.sleep(3)  # let the demo/replay source fill the window
        for _ in range(3): update(0)
        fig.savefig(a.save, dpi=120); print("saved", a.save)
    else:
        plt.show()


if __name__ == "__main__":
    main()
