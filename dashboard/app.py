from __future__ import annotations

import csv
import io
import re
import threading
import time
from collections import deque
from datetime import datetime, timezone
from typing import Any

import serial
import serial.tools.list_ports
from flask import Flask, jsonify, render_template, request, Response

app = Flask(__name__)

BAUD_DEFAULT = 115200
MAX_EVENTS = 3000

lock = threading.RLock()
serial_conn: serial.Serial | None = None
reader_thread: threading.Thread | None = None
reader_stop = threading.Event()

state: dict[str, Any] = {
    "connected": False,
    "port": "COM5",
    "baud": BAUD_DEFAULT,
    "status": "Disconnected",
    "last_line": "",
    "last_error": "",
    "sweep_active": False,
    "sweep_complete": False,
    "current_round": 0,
    "target_rounds": None,
    "latest_ed": {},        # channel -> latest raw ED value
    "round_ed": {},         # round -> channel -> raw ED
    "sel": None,
    "adapt": None,
    "history": [],
    "events": deque(maxlen=MAX_EVENTS),
    "markers": [],
    "started_at": None,
}

# Firmware telemetry formats:
# ED,timestamp,round,channel,level
# SEL,round,single_recommendation,average_recommendation,busy_recommendation
# ADAPT,round,candidate_channel,selected_channel,candidate_score,selected_score,switched
RE_ED = re.compile(r"^ED,(-?\d+),(\d+),(\d+),(-?\d+)$")
RE_SEL = re.compile(r"^SEL,(\d+),(\d+),(\d+),(\d+)$")
RE_ADAPT = re.compile(r"^ADAPT,(\d+),(\d+),(\d+),(-?\d+),(-?\d+),([01])$")
RE_START = re.compile(r"^SWEEP_START,([^,]+),([^,]+),([^,]+),([^,]+),([^,]+)$")


def add_event(kind: str, line: str, **fields: Any) -> None:
    state["events"].append({
        "time": datetime.now().strftime("%H:%M:%S"),
        "kind": kind,
        "line": line,
        **fields,
    })


def process_line(raw: str) -> None:
    line = raw.strip().replace("\x00", "")
    if not line:
        return
    with lock:
        state["last_line"] = line

        m = RE_START.match(line)
        if m:
            state["sweep_active"] = True
            state["sweep_complete"] = False
            state["current_round"] = 0
            try:
                # Firmware prints duration, rounds, ED baseline, threshold, repetitions.
                state["target_rounds"] = int(m.group(2))
            except ValueError:
                state["target_rounds"] = None
            state["round_ed"] = {}
            add_event("SWEEP_START", line)
            return

        m = RE_ED.match(line)
        if m:
            timestamp, rnd, channel, level = map(int, m.groups())
            if 11 <= channel <= 26:
                state["latest_ed"][str(channel)] = level
                state["round_ed"].setdefault(str(rnd), {})[str(channel)] = level
                state["current_round"] = max(state["current_round"], rnd)
                add_event("ED", line, timestamp=timestamp, round=rnd,
                          channel=channel, level=level)
            return

        m = RE_SEL.match(line)
        if m:
            rnd, single, average, busy = map(int, m.groups())
            state["sel"] = {
                "round": rnd, "single": single,
                "average": average, "busy": busy,
            }
            add_event("SEL", line, round=rnd, single=single,
                      average=average, busy=busy)
            update_history(rnd)
            return

        m = RE_ADAPT.match(line)
        if m:
            rnd, candidate, selected, candidate_score, selected_score, switched = m.groups()
            state["adapt"] = {
                "round": int(rnd),
                "candidate": int(candidate),
                "selected": int(selected),
                "candidate_score": int(candidate_score),
                "selected_score": int(selected_score),
                "switched": bool(int(switched)),
            }
            add_event("ADAPT", line, **state["adapt"])
            update_history(int(rnd))
            return

        if line == "SWEEP_END":
            state["sweep_active"] = False
            state["sweep_complete"] = True
            add_event("SWEEP_END", line)
            return

        if line.startswith("DWELL,") or line == "DWELL_END":
            add_event("DWELL", line)
            return

        if line.startswith("DWB,") or line.startswith("DWI,") or line.startswith("DWR,"):
            # Preserve raw telemetry for CSV without flooding the event feed.
            add_event("RAW_DWELL", line)
            return

        if "unknown command" in line.lower() or line.startswith("Err"):
            add_event("CLI", line)
        elif line.startswith(">"):
            add_event("CLI", line)


def update_history(rnd: int) -> None:
    existing = next((x for x in state["history"] if x["round"] == rnd), None)
    if existing is None:
        existing = {"round": rnd, "single": None, "average": None,
                    "busy": None, "candidate": None, "adaptive": None,
                    "switched": None}
        state["history"].append(existing)
        state["history"].sort(key=lambda x: x["round"])
    if state["sel"] and state["sel"]["round"] == rnd:
        existing.update({
            "single": state["sel"]["single"],
            "average": state["sel"]["average"],
            "busy": state["sel"]["busy"],
        })
    if state["adapt"] and state["adapt"]["round"] == rnd:
        existing.update({
            "candidate": state["adapt"]["candidate"],
            "adaptive": state["adapt"]["selected"],
            "switched": state["adapt"]["switched"],
        })


def serial_reader(conn: serial.Serial) -> None:
    try:
        while not reader_stop.is_set():
            try:
                raw = conn.readline()
            except (serial.SerialException, OSError) as exc:
                with lock:
                    state["last_error"] = str(exc)
                    state["status"] = f"Serial read error: {exc}"
                break
            if raw:
                process_line(raw.decode("utf-8", errors="replace"))
    finally:
        with lock:
            state["connected"] = False
            state["status"] = "Disconnected"
            if serial_conn is conn:
                pass
        try:
            conn.close()
        except Exception:
            pass


def connect_serial(port: str, baud: int) -> tuple[bool, str]:
    global serial_conn, reader_thread
    disconnect_serial()
    try:
        conn = serial.Serial(port=port, baudrate=baud, timeout=0.25,
                             bytesize=serial.EIGHTBITS,
                             parity=serial.PARITY_NONE,
                             stopbits=serial.STOPBITS_ONE)
        # Do not toggle DTR/RTS intentionally; opening a port can still cause
        # board-specific reset behaviour depending on the USB-UART bridge.
        with lock:
            state["port"] = port
            state["baud"] = baud
            state["connected"] = True
            state["status"] = f"Connected · {port} · {baud}"
            state["last_error"] = ""
            state["started_at"] = datetime.now(timezone.utc).isoformat()
        reader_stop.clear()
        reader_thread = threading.Thread(target=serial_reader, args=(conn,), daemon=True)
        reader_thread.start()
        serial_conn = conn
        return True, state["status"]
    except Exception as exc:
        with lock:
            state["connected"] = False
            state["status"] = "Connection failed"
            state["last_error"] = str(exc)
        return False, str(exc)


def disconnect_serial() -> None:
    global serial_conn
    reader_stop.set()
    old = serial_conn
    serial_conn = None
    if old is not None:
        try:
            old.close()
        except Exception:
            pass
    with lock:
        state["connected"] = False
        state["status"] = "Disconnected"


@app.route("/")
def index():
    return render_template("index.html")


@app.get("/api/ports")
def ports():
    return jsonify([{"device": p.device, "description": p.description}
                    for p in serial.tools.list_ports.comports()])


@app.post("/api/connect")
def api_connect():
    data = request.get_json(silent=True) or {}
    port = str(data.get("port", "COM5"))
    try:
        baud = int(data.get("baud", BAUD_DEFAULT))
    except (TypeError, ValueError):
        return jsonify(ok=False, error="Invalid baud rate"), 400
    ok, message = connect_serial(port, baud)
    return jsonify(ok=ok, message=message), (200 if ok else 400)


@app.post("/api/command")
def api_command():
    data = request.get_json(silent=True) or {}
    command = str(data.get("command", "")).strip()
    if not command or len(command) > 120 or any(ch in command for ch in "\r\n"):
        return jsonify(ok=False, error="Enter one CLI command (1–120 characters)."), 400
    conn = serial_conn
    if conn is None or not conn.is_open:
        return jsonify(ok=False, error="Connect the dashboard to the board first."), 400
    try:
        conn.write((command + "\r\n").encode("ascii", errors="strict"))
        conn.flush()
        with lock:
            add_event("TX", "> " + command)
        return jsonify(ok=True)
    except Exception as exc:
        return jsonify(ok=False, error=str(exc)), 400


@app.post("/api/disconnect")
def api_disconnect():
    disconnect_serial()
    return jsonify(ok=True)


@app.get("/api/state")
def api_state():
    with lock:
        payload = {k: v for k, v in state.items() if k != "events"}
        payload["events"] = list(state["events"])[-80:]
        payload["latest_ed"] = dict(state["latest_ed"])
        payload["round_ed"] = state["round_ed"]
        payload["history"] = state["history"]
        payload["markers"] = state["markers"]
    return jsonify(payload)


@app.post("/api/marker")
def marker():
    data = request.get_json(silent=True) or {}
    label = str(data.get("label", "Marker"))[:40]
    with lock:
        item = {
            "label": label,
            "time": datetime.now().strftime("%H:%M:%S"),
            "round": state["current_round"],
            "ed": dict(state["latest_ed"]),
        }
        state["markers"].append(item)
        add_event("MARKER", f"MARKER,{label}", label=label)
    return jsonify(ok=True, marker=item)


@app.get("/api/export.csv")
def export_csv():
    with lock:
        rows = []
        for rnd, channels in sorted(state["round_ed"].items(), key=lambda x: int(x[0])):
            for channel, level in sorted(channels.items(), key=lambda x: int(x[0])):
                rows.append({"round": rnd, "channel": channel, "ed_raw": level})
        history = list(state["history"])
    output = io.StringIO()
    writer = csv.writer(output)
    writer.writerow(["record_type", "round", "channel", "ed_raw",
                     "single_channel", "average_channel", "busy_channel",
                     "adaptive_candidate", "adaptive_selected",
                     "candidate_score", "selected_score", "switched"])
    for row in rows:
        writer.writerow(["ED", row["round"], row["channel"], row["ed_raw"],
                         "", "", "", "", "", "", "", ""])
    for h in history:
        writer.writerow(["SELECTION", h["round"], "", "",
                         h["single"], h["average"], h["busy"],
                         h["candidate"], h["adaptive"], "", "", h["switched"]])
    content = output.getvalue()
    return Response(content, mimetype="text/csv",
                    headers={"Content-Disposition": "attachment; filename=pic32bz6_rf_survey.csv"})


if __name__ == "__main__":
    app.run(host="127.0.0.1", port=8000, debug=False, threaded=True)
