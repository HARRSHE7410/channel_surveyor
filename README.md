# PIC32-BZ6 Adaptive RF Channel Surveyor
### 2.4 GHz IEEE 802.15.4 Energy Detection and Channel Selection

A hardware-based RF channel assessment platform using the PIC32-BZ6 Curiosity Board. The system scans all 16 IEEE 802.15.4 channels in the 2.4 GHz band, streams energy-detection measurements to a PC, and evaluates channel-selection strategies under different RF conditions.

## 1. Project objectives

- Measure energy activity across IEEE 802.15.4 channels 11–26.
- Implement repeatable PHY energy-detection sweeps.
- Compare single-reading, average-energy and busy-time channel-selection strategies.
- Implement an EWMA-based adaptive selector with hysteresis.
- Visualize live measurements through a Python dashboard.
- Evaluate recorded measurements under idle and download conditions.

## 2. System architecture

```text
PIC32-BZ6 Curiosity Board
          |
          v
  IEEE 802.15.4 PHY
          |
          v
  Energy Detection Scan
    Channels 11–26
          |
          v
    UART / USB Serial
          |
          v
   Python Flask Dashboard
          |
     +----+------+
     |           |
     v           v
 Live Charts   CSV Logging
                 |
                 v
          Offline Analysis
                 |
                 v
       Selection Comparisons
                 |
                 v
          Results and Plots
```

## 3. Hardware and software

**Hardware**
- Microchip PIC32-BZ6 Curiosity Board
- PIC32WM-BZ6204UE wireless module
- On-board 2.4 GHz IEEE 802.15.4 radio

**Firmware development**
- MPLAB X IDE
- MPLAB Harmony
- Microchip PIC32CX-BZ6 device support
- XC32 compiler

**Host software**
- Python
- Flask
- PySerial
- HTML, CSS and JavaScript
- Chart.js

## 4. Firmware implementation

The firmware extends Microchip's `p2p_phy` example.

Implemented functionality:
- PHY energy-detection callback.
- Sequential channel sweep across channels 11–26.
- Configurable dwell and sweep parameters.
- Finite and continuous sweep operation.
- `sweepStop` command.
- UART telemetry for energy measurements and selector results.
- Three baseline channel-selection methods.
- EWMA-based adaptive selection with hysteresis.

### Adaptive selector

The adaptive selector maintains an exponentially weighted moving average of energy measurements.

Its purpose is to reduce sensitivity to short-lived measurement fluctuations.

A hysteresis condition requires an alternative channel to provide a sufficient improvement before changing the recommendation. A minimum interval between switches further reduces unnecessary changes.

The implemented configuration uses:
- EWMA coefficient: α = 0.25
- Minimum improvement: 8 ED levels
- Minimum interval: 3 sweep rounds

The selector generates a channel recommendation. It does not automatically migrate an active network or retune an operating network.

## 5. Channel-selection methods

| Method | Selection criterion |
|---|---|
| Single | Lowest most-recent energy reading |
| Average | Lowest average energy over the observation window |
| Busy-time | Lowest fraction of readings above the ED threshold |
| EWMA adaptive | Smoothed energy estimate with hysteresis |

The offline analysis also includes two references:

- **Random:** Average performance of random channel selection.
- **Oracle:** Best channel identified using future measurements. This is a hindsight reference, not a deployable selection algorithm.

## 6. Experimental evaluation

The recorded-data analysis considers three RF conditions:

1. **Off:** Hotspot disabled.
2. **Idle:** Hotspot connected without sustained download traffic.
3. **Download:** Hotspot operating under download traffic.

The project also includes threshold-sensitivity analyses at ED levels 20, 30 and 45.

The performance metric is the percentage of time the selected channel experiences energy readings above the chosen threshold during the subsequent evaluation window. Lower values indicate less measured energy activity.

## 7. Experimental results

### Main results — ED threshold 30

Busy-time of the selected channel over the next 15 seconds. Values are mean ± standard deviation across recorded runs.

| Method | Off | Idle | Download |
|---|---:|---:|---:|
| Single | 6.0% ± 8.2 | 9.6% ± 11.5 | 11.4% ± 10.3 |
| Average | 3.4% ± 5.3 | 4.4% ± 4.1 | 10.3% ± 6.8 |
| Busy-time | 3.4% ± 5.4 | 4.5% ± 1.9 | 10.5% ± 4.0 |
| Random | 13.9% ± 18.5 | 22.4% ± 4.6 | 45.9% ± 25.9 |
| Oracle | 0.0% ± 0.0 | 0.0% ± 0.0 | 2.2% ± 3.9 |

### Interpretation

- Average selection achieved the lowest mean busy-time during the download condition among the three practical baseline methods.
- Busy-time selection produced comparable results, with lower variability in the idle condition.
- Both methods substantially outperformed random selection in the recorded conditions.
- Single-reading selection showed greater sensitivity to short-term measurement variation.
- Oracle performance represents an idealized hindsight reference and cannot be achieved using only past measurements.

### Threshold sensitivity

The measured results vary substantially with the ED threshold.

| Threshold | Average: Download | Busy-time: Download | Random: Download |
|---|---:|---:|---:|
| 20 | 30.0% | 27.0% | 64.8% |
| 30 | 10.3% | 10.5% | 45.9% |
| 45 | 4.9% | 4.7% | 21.8% |

This demonstrates why threshold selection matters when interpreting energy-detection measurements.

The threshold is an analysis parameter, not a calibrated measurement of packet loss or actual channel utilization.

## 8. Results and visualizations

Existing generated results are available in:

```text
results/
├── decisions.csv
├── per_run.csv
├── summary.csv
├── summary.md
├── summary_all.md
├── fig_channels.png
├── fig_methods.png
├── fig_methods_t30.png
├── fig_heatmap_off.png
├── fig_heatmap_idle.png
└── fig_heatmap_download.png
```

Additional threshold-specific results are preserved in:

```text
results_t20/
results_t30/
results_t45/
```

The raw measurement recordings are preserved in `data/`.

## 9. Dashboard

The Flask dashboard provides:
- Serial connection management.
- Live 16-channel energy visualization.
- Channel-selection recommendations.
- Adaptive selector telemetry.
- Sweep history and telemetry log.
- Board command interface.
- Baseline and interference markers.
- CSV export.

The dashboard displays raw PHY ED levels, not calibrated dBm measurements.

## 10. Important limitations

1. Energy detection measures received RF energy, not successful packet reception.
2. The detector cannot identify whether energy originates from Wi-Fi, Bluetooth, Zigbee or another source.
3. A low ED reading does not guarantee low packet loss or high network throughput.
4. Results depend on the environment, board position, RF source configuration and measurement duration.
5. The project uses one PIC32-BZ6 board. Packet delivery ratio and end-to-end network performance were not measured.
6. The onboard adaptive selector's anomalous telemetry requires separate verification before claiming experimentally demonstrated adaptive switching.
7. The current implementation recommends channels; it does not perform automatic network migration.

## 11. Future improvements

- Validate the adaptive selector using controlled RF interference.
- Verify the onboard telemetry against the exact flashed firmware image.
- Add a second wireless node to measure packet delivery ratio.
- Compare energy-based recommendations against actual communication reliability.
- Explore automatic channel migration with network-level coordination.

## 12. Acknowledgements

The firmware is based on Microchip Technology's `wireless_apps_pic32_bz6` P2P PHY example and MPLAB Harmony framework. Original project modifications are documented in the firmware directory.

---

**Project outcome:** A working PIC32-BZ6-based RF energy survey platform with a live PC dashboard, multiple channel-selection strategies, an EWMA-based adaptive selector implementation, and recorded-data performance evaluation.