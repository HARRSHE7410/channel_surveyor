#!/usr/bin/env python3
"""
logger.py - record ED (energy detection) readings from the PIC32-BZ6 to a CSV.

Two modes
  --driver firmware  (default) board runs its own sweep ("sweep,<dur>,<rounds>")
  --driver python    fallback: Python sends setChannel + phyEdScan for each channel
                     (needs only the PHY_EdEndCallback part of the firmware change)

Examples
  python logger.py --list
  python logger.py --port COM5 --label off --seconds 120 --out ../data/off_run1.csv
  python logger.py --port COM5 --label download --seconds 120 --out ../data/download_run1.csv
"""
import argparse, csv, re, sys, time
import serial
from serial.tools import list_ports

RE_START = re.compile(r"SWEEP_START,(\d+),(\d+),(-?\d+)")
RE_ED    = re.compile(r"ED,(\d+),(\d+),(\d+),(\d+)")
RE_ONE   = re.compile(r"ED_SINGLE,(\d+),(\d+)")
RE_SEL   = re.compile(r"SEL,(\d+),(\d+),(\d+),(\d+)")
FIRST, LAST = 11, 26


def readline(ser):
    raw = ser.readline()
    return raw.decode("ascii", errors="ignore").strip() if raw else ""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--list", action="store_true", help="list serial ports and exit")
    ap.add_argument("--port")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--label", default="run", help="condition name, e.g. off / idle / download")
    ap.add_argument("--duration", type=int, default=2, help="ED scan duration setting 0-14 (keep small!)")
    ap.add_argument("--seconds", type=float, default=120, help="recording length")
    ap.add_argument("--thr", type=int, default=30, help="busy threshold used by the ON-BOARD selector")
    ap.add_argument("--reps", type=int, default=1, help="scans per channel per round (settling test)")
    ap.add_argument("--driver", choices=["firmware", "python"], default="firmware")
    ap.add_argument("--out", help="CSV path (default data/<label>_<time>.csv)")
    a = ap.parse_args()

    if a.list:
        for p in list_ports.comports():
            print(p.device, "-", p.description)
        return
    if not a.port:
        sys.exit("give --port (use --list to see ports)")
    out = a.out or f"../data/{a.label}_{time.strftime('%Y%m%d_%H%M%S')}.csv"

    ser = serial.Serial(a.port, a.baud, timeout=0.5)
    time.sleep(0.3)
    ser.reset_input_buffer()
    ser.write(b"sweepStop\r\n")
    time.sleep(0.3)
    ser.reset_input_buffer()

    rows, base, nsel = 0, None, 0
    selpath = out[:-4] + "_sel.csv" if out.endswith(".csv") else out + "_sel.csv"
    selfile = open(selpath, "w", newline="")
    selw = csv.writer(selfile)
    selw.writerow(["label", "host_s", "round", "single", "avg", "busy"])
    t0 = time.time()
    with open(out, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["label", "host_s", "fw_ms", "round", "channel", "level", "rssi_base"])

        if a.driver == "firmware":
            ser.write(f"sweep,{a.duration},0,{a.thr},{a.reps}\r\n".encode())
            print("sweep started; Ctrl-C to stop early")
            try:
                while time.time() - t0 < a.seconds:
                    line = readline(ser)
                    if not line:
                        continue
                    m = RE_START.search(line)
                    if m:
                        base = int(m.group(3)); print("rssi_base =", base); continue
                    m = RE_ED.search(line)
                    if m:
                        fw_ms, rnd, ch, lvl = map(int, m.groups())
                        w.writerow([a.label, f"{time.time()-t0:.3f}", fw_ms, rnd, ch, lvl,
                                    "" if base is None else base])
                        rows += 1
                        if rows % 64 == 0:
                            print(f"{rows} readings, {time.time()-t0:.0f}s", end="\r")
                    m = RE_SEL.search(line)
                    if m:
                        selw.writerow([a.label, f"{time.time()-t0:.3f}"] + list(m.groups())); nsel += 1
                    elif "ERROR" in line:
                        print("\nBOARD:", line)
            except KeyboardInterrupt:
                pass
            ser.write(b"sweepStop\r\n")
        else:  # python-driven fallback
            rnd = 0
            try:
                while time.time() - t0 < a.seconds:
                    rnd += 1
                    for ch in range(FIRST, LAST + 1):
                        ser.write(f"setChannel,{ch}\r\n".encode())
                        time.sleep(0.05)
                        ser.reset_input_buffer()
                        ser.write(f"phyEdScan,{a.duration}\r\n".encode())
                        end = time.time() + 6
                        while time.time() < end:
                            m = RE_ONE.search(readline(ser))
                            if m:
                                w.writerow([a.label, f"{time.time()-t0:.3f}", "", rnd,
                                            int(m.group(1)), int(m.group(2)), ""])
                                rows += 1
                                break
                        else:
                            print(f"\ntimeout on channel {ch}")
            except KeyboardInterrupt:
                pass
    ser.close(); selfile.close()
    print(f"\nsaved {rows} readings -> {out}  ({nsel} on-board selections -> {selpath})")
    if rows == 0:
        print("NO READINGS: check port/baud, that the new firmware is flashed, and type 'sweep,2,1' in Tera Term.")


if __name__ == "__main__":
    main()
