# PIC32-BZ6 Adaptive RF Channel Monitor

Local Flask + pyserial + Chart.js dashboard for the existing PIC32-BZ6 UART telemetry.
The C firmware is not modified.

## Requirements
- Windows 10/11
- Python 3.10+
- PIC32-BZ6 board connected over USB-UART
- Tera Term or another serial program must be CLOSED while the dashboard owns COM5
- Internet access in the browser for the Chart.js CDN (the Python backend itself is local)

## Run
Open PowerShell in this folder:

```powershell
py -m venv .venv
.\.venv\Scripts\Activate.ps1
py -m pip install -r requirements.txt
py app.py
```

Open `http://127.0.0.1:8000` in Chrome or Edge. Select COM5 and 115200, then Connect.
Press F11 for the presentation view.

## Demo
1. Close Tera Term completely; Windows serial ports are normally exclusive.
2. Connect the dashboard to COM5 at 115200.
3. Use the **Board CLI** command box to send commands, for example `sweep 5 5 30 1`, `dwell 14 100 30 0`, or `sweepStop`.
4. The dashboard reads the board response, updates the chart and selection cards, and records telemetry.
5. Use Mark Baseline / Mark Interference during a controlled comparison.
6. Export CSV after the test.

## Telemetry formats parsed
- `SWEEP_START,duration,rounds,ed_baseline,busy_threshold,repetitions`
- `ED,timestamp,round,channel,raw_level`
- `SEL,round,single_channel,average_channel,busy_channel`
- `ADAPT,round,candidate_channel,selected_channel,candidate_score,selected_score,switched`
- `SWEEP_END`

The field interpretation above follows the current firmware output contract used for this dashboard. If the C implementation's exact selector definitions differ, update the labels in the UI and README to match the implementation.

## Important limitations
- ED is displayed as a raw PHY value, not dBm.
- The adaptive output is a recommendation; the firmware does not automatically retune/migrate an active network.
- Raw dwell records are retained in the live event log but are not included in the ED channel chart.
- This initial dashboard is read-only: it does not send CLI commands. Disconnect it before using Tera Term to type commands.
- A serial port is generally exclusive on Windows. Do not leave Tera Term connected while the dashboard is connected.
