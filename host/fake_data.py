#!/usr/bin/env python3
"""
fake_data.py - SYNTHETIC data to test analyze.py / dashboard.py before the board is available.
NEVER put these numbers in results or the README. Real data comes from logger.py.
"""
import csv, os, random

def gen(label, duty, seed, seconds=120, per_scan_ms=80):
    rnd = random.Random(seed)
    rows, t, rnum = [], 0.0, 0
    # pretend a Wi-Fi network sits on its channel 6 => 802.15.4 channels ~16-19
    wifi_ch = {16: 1.0, 17: 1.0, 18: 0.9, 19: 0.7, 15: 0.3, 20: 0.2}
    state_on, state_until = False, 0.0
    while t < seconds:
        rnum += 1
        for ch in range(11, 27):
            if t >= state_until:                       # bursty on/off process
                state_on = rnd.random() < duty
                state_until = t + rnd.uniform(0.2, 2.0)
            lvl = rnd.gauss(8, 1.5)
            if state_on and ch in wifi_ch:
                lvl += wifi_ch[ch] * rnd.uniform(25, 60)
            rows.append([label, f"{t:.3f}", int(t * 1000), rnum, ch, max(0, min(255, int(lvl))), -91])
            t += per_scan_ms / 1000
    return rows

if __name__ == "__main__":
    os.makedirs("../data/fake", exist_ok=True)
    for label, duty in (("off", 0.0), ("idle", 0.2), ("download", 0.7)):
        for r in range(1, 4):
            with open(f"../data/fake/{label}_run{r}.csv", "w", newline="") as f:
                w = csv.writer(f)
                w.writerow(["label", "host_s", "fw_ms", "round", "channel", "level", "rssi_base"])
                w.writerows(gen(label, duty, seed=sum(map(ord, label)) * 100 + r))
    print("wrote synthetic files to ../data/fake  (TEST ONLY)")
