# Lab checklist (tick in order; stop and send me the output when a step fails)

Bring: board, antenna, USB data cable, phone (2.4 GHz hotspot), this folder + p2p_phy.zip on a pen drive.

## A. Board and serial (30 min)
- [ ] Antenna on, J801 cap on, board plugged in.
- [ ] Device Manager -> Ports: a COM port appears?  (if NOT: ask for a USB-serial adapter; send me a screenshot)
- [ ] Tera Term: that COM port, 115200, 8 data bits, no parity, 1 stop bit.
- [ ] (Optional quick test) flash `p2p_phy/hex/P2P_Phy.X.production.hex` with MPLAB IPE. Type `getChannel`. Anything printed = serial works.

## B. Build (30-60 min)
- [ ] MPLAB X opens `p2p_phy/firmware/P2P_Phy.X`; Clean and Build UNCHANGED -> BUILD SUCCESSFUL.
- [ ] Copy the 3 files from `firmware/replace_these/` over the originals. Build again.
- [ ] Build fails? Send the FIRST line containing "error".
- [ ] Program the board.

## C. Prove it works (20 min)
- [ ] `phyEdScan,2` prints `ED_SINGLE,<ch>,<level>`.
- [ ] `sweep,2,2` prints 32 lines `ED,...` (2 rounds x 16 channels) then `SWEEP_END`.
- [ ] CHANNEL CHECK (important): phone 2.4 GHz hotspot ON, phone next to the antenna, streaming video.
      Run `sweep,2,10`. Some channels must be clearly higher than the rest, and they should move
      with the hotspot's Wi-Fi channel (Wi-Fi ch 1 ~ 802.15.4 ch 11-14, ch 6 ~ 16-19, ch 11 ~ 21-24).
      If ALL 16 channels look identical, STOP and send me the output.
- [ ] Write down the hotspot's Wi-Fi channel (Windows: `netsh wlan show networks mode=bssid`).

## D. Record data (about 1 hour)
Close Tera Term first. From `host/`:
```
pip install -r requirements.txt
python logger.py --list
python logger.py --port COMx --label off      --seconds 120 --out ../data/off_run1.csv
python logger.py --port COMx --label idle     --seconds 120 --out ../data/idle_run1.csv
python logger.py --port COMx --label download --seconds 120 --out ../data/download_run1.csv
```
- [ ] 5 runs per label (off = hotspot off; idle = connected, nothing running; download = large download running). Same board position every time.
- [ ] If the sweep misbehaves: `--driver python` is the fallback.

## E. Results (30 min)
```
python analyze.py "../data/*.csv" --out ../results
python dashboard.py --port COMx
```
- [ ] Look at `results/summary.md` and the figures. Send them to me before writing conclusions.
- [ ] Record a 1-minute video: dashboard, hotspot on, bars rise, recommendation changes.
- [ ] Fill the results into README.md, commit, push to GitHub.
