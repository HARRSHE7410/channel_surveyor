#!/usr/bin/env python3
"""Live dashboard for the PIC32-BZ6 802.15.4 channel surveyor.

Reads the firmware's serial lines:
  SWEEP_START,dur,rounds,rssi_base,thr,reps
  ED,ms,round,channel,level
  SEL,round,single,avg,busy      (on-board picks, printed after 5 sweeps)

Panels: mean energy per channel (last 5 sweeps, same window as the firmware)
with Wi-Fi channel overlays and the board's picks, a channel-vs-time heatmap,
and a timeline of each method's pick with its switch count.

Run:  python3 dashboard2.py --port /dev/ttyACM0 --threshold 30
Close other serial programs (picocom, logger) first.
"""
import argparse
import collections
import threading

import matplotlib.pyplot as plt
import numpy as np
import serial
from matplotlib.animation import FuncAnimation

CH = list(range(11, 27))
WINDOW = 5  # sweeps averaged, matches ED_HIST in the firmware

ap = argparse.ArgumentParser()
ap.add_argument("--port", default="/dev/ttyACM0")
ap.add_argument("--baud", type=int, default=115200)
ap.add_argument("--threshold", type=int, default=30)
ap.add_argument("--duration", type=int, default=2)
ap.add_argument("--hist", type=int, default=60, help="sweeps kept for heatmap")
a = ap.parse_args()

lock = threading.Lock()
state = {"base": -94, "thr": a.threshold}
cur = np.full(16, np.nan)
heat = collections.deque(maxlen=a.hist)
sel = {k: collections.deque(maxlen=a.hist) for k in ("single", "avg", "busy")}
ser = None


def reader():
    global ser, cur
    ser = serial.Serial(a.port, a.baud, timeout=0.5)
    ser.write(f"sweep,{a.duration},0,{a.threshold},1\r\n".encode())
    while True:
        try:
            line = ser.readline().decode(errors="ignore").strip()
        except serial.SerialException:
            return
        p = line.split(",")
        try:
            if p[0] == "SWEEP_START" and len(p) >= 5:
                with lock:
                    state["base"] = int(p[3])
                    state["thr"] = int(p[4])
            elif p[0] == "ED" and len(p) == 5:
                ch, lvl = int(p[3]), int(p[4])
                if 11 <= ch <= 26:
                    cur[ch - 11] = lvl
                    if ch == 26:
                        with lock:
                            heat.append(cur.copy())
            elif p[0] == "SEL" and len(p) == 5:
                with lock:
                    for k, v in zip(("single", "avg", "busy"), p[2:5]):
                        sel[k].append(int(v))
        except ValueError:
            pass


def stop_sweep(_evt=None):
    try:
        if ser:
            ser.write(b"sweepStop\r\n")
    except Exception:
        pass


threading.Thread(target=reader, daemon=True).start()

fig = plt.figure(figsize=(14, 8))
gs = fig.add_gridspec(2, 2, height_ratios=[3, 2])
ax_bar = fig.add_subplot(gs[0, 0])
ax_heat = fig.add_subplot(gs[0, 1])
ax_sel = fig.add_subplot(gs[1, :])
fig.canvas.mpl_connect("close_event", stop_sweep)
MARK = {"single": ("v", "black"), "avg": ("s", "tab:green"), "busy": ("^", "tab:purple")}


def update(_frame):
    with lock:
        H = np.array(heat) if heat else np.zeros((0, 16))
        S = {k: list(v) for k, v in sel.items()}
        base, thr = state["base"], state["thr"]

    # --- panel 1: mean energy, last 5 sweeps ---
    ax_bar.clear()
    win = H[-WINDOW:].mean(axis=0) if len(H) else np.zeros(16)
    colors = ["tab:red" if v > thr else "tab:blue" for v in win]
    ax_bar.bar(CH, win, color=colors)
    ax_bar.axhline(thr, color="gray", ls="--", lw=1)
    for wch in (1, 6, 11):  # nominal 20 MHz Wi-Fi channels on the 802.15.4 axis
        x = (2412 + 5 * (wch - 1) - 2405) / 5 + 11
        ax_bar.axvspan(x - 2, x + 2, color="tab:orange", alpha=0.12)
        ax_bar.text(x, 64, f"Wi-Fi {wch}", ha="center", fontsize=8, color="tab:orange")
    for k, (m, c) in MARK.items():
        if S[k]:
            ch = S[k][-1]
            ax_bar.plot(ch, win[ch - 11] + 3, m, color=c, ms=10, label=f"{k}: ch {ch}")
    if any(S.values()):
        ax_bar.legend(loc="upper left", fontsize=8, title="on-board picks")
    ax_bar.set_ylim(0, 70)
    ax_bar.set_xticks(CH)
    ax_bar.set_xlabel("IEEE 802.15.4 channel")
    ax_bar.set_ylabel(f"mean ED level (dBm = level {base:+d})")
    ax_bar.set_title(f"Last {WINDOW} sweeps, busy threshold {thr} (red = above)")

    # --- panel 2: heatmap ---
    ax_heat.clear()
    if len(H):
        ax_heat.imshow(H.T, aspect="auto", origin="lower", vmin=0, vmax=60,
                       cmap="viridis", extent=[-len(H), 0, 10.5, 26.5])
    ax_heat.set_yticks(CH)
    ax_heat.set_xlabel("sweeps ago (one sweep is about 1.3 s)")
    ax_heat.set_ylabel("channel")
    ax_heat.set_title("Energy over time")

    # --- panel 3: picks over time ---
    ax_sel.clear()
    for k, (m, c) in MARK.items():
        v = S[k]
        if v:
            sw = int(np.sum(np.diff(v) != 0))
            ax_sel.step(range(len(v)), v, where="post", color=c, marker=m,
                        ms=4, label=f"{k} ({sw} switches)")
    ax_sel.set_ylim(10.5, 26.5)
    ax_sel.set_yticks(CH)
    ax_sel.set_xlabel("decision number (one per sweep)")
    ax_sel.set_ylabel("chosen channel")
    ax_sel.set_title("Channel chosen by the board, per method")
    if any(S.values()):
        ax_sel.legend(loc="upper right", fontsize=8, ncol=3)
    fig.tight_layout()


ani = FuncAnimation(fig, update, interval=700, cache_frame_data=False)
plt.show()
stop_sweep()
