# Firmware changes (on top of Microchip `p2p_phy`)

Base: Microchip-MPLAB-Harmony/wireless_apps_pic32_bz6 ->
`apps/ieee_802_15_4/PHY/p2p_phy` (copied 17 Dec 2026). All other code is unchanged Microchip code.

## Why a change is needed
The example's `phyEdScan` starts one energy scan on the *current* channel, but
`PHY_EdEndCallback()` is an empty weak stub, so the result is never printed.

## What was added (3 files, +169 lines, see `sweep.patch`)
| File | Change |
|---|---|
| `app_p2p_phy.c` | strong `PHY_EdEndCallback()`; sweep state machine over channels 11-26; new `APP_ED_SWEEP_STEP` case in the task handler |
| `app_p2p_phy.h` | new message id + two prototypes |
| `app_phy_cmd_processor.c` | new serial commands `sweep,<duration>,<rounds>` and `sweepStop` |

## Design
The PHY callback only stores the level and posts a message to the application queue.
Printing, channel change and the next scan start run in the application task, not inside the PHY callback.

## Serial output (115200 8N1)
```
SWEEP_START,<duration>,<rounds>,<rssi_base_dBm>
ED,<ms>,<round>,<channel>,<level>
SWEEP_END
ED_SINGLE,<channel>,<level>        <- plain phyEdScan
```
Per Microchip's header: power [dBm] = rssi_base + level.
Scan time per channel = 960 x (2^duration + 1) symbols x 16 us:
duration 0 = 30.7 ms, 2 = 76.8 ms, 4 = 261 ms, 8 = about 3.9 s (too slow for a sweep).

## Status
Syntax-checked on a PC with stub headers only. NOT yet compiled with XC32 and NOT yet run on the board.

## How to apply
Option A: copy the three files from `replace_these/` over the same paths in
`p2p_phy/firmware/src/...` (same folder layout).
Option B: from the `p2p_phy` folder run `git apply firmware/sweep.patch`.
