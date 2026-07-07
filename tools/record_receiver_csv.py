#!/usr/bin/env python3
"""Record IMU CSV samples printed by the ESP receiver.

The receiver firmware prints lines like:
CSV,t_ms,seq,ax,ay,az,gx,gy,gz,p0,p1,p2,p3,mask,imu_status

This script adds the human label and host timestamp, then writes an IMU-only CSV.
"""

from __future__ import annotations

import argparse
import csv
import re
import sys
import time
from datetime import datetime
from pathlib import Path

try:
    import serial
    from serial.tools import list_ports
except ImportError:  # pragma: no cover - depends on local environment
    print("pyserial is required. Install it with: python -m pip install pyserial")
    raise SystemExit(2)


FIELDNAMES = [
    "session",
    "label",
    "trial",
    "host_time_iso",
    "host_time_ms",
    "source_t_ms",
    "seq",
    "ax",
    "ay",
    "az",
    "gx",
    "gy",
    "gz",
    "imu_status",
]

PROJECT_ROOT = Path(__file__).resolve().parents[1]
DEFAULT_OUT_DIR = PROJECT_ROOT / "data" / "raw"

KNOWN_LABELS = [
    "idle_still",
    "idle_horizontal",
    "idle_vertical",
    "move_horizontal",
    "move_vertical",
    "transition_h2v",
    "transition_v2h",
    "transition_any",
]


def safe_name(text: str) -> str:
    return re.sub(r"[^A-Za-z0-9_.-]+", "_", text).strip("_") or "sample"


def list_serial_ports() -> list[str]:
    ports = list(list_ports.comports())
    if not ports:
        return []

    print("Available serial ports:")
    for item in ports:
        print(f"  {item.device:8s} {item.description}")
    return [item.device for item in ports]


def parse_csv_line(line: str) -> dict[str, str] | None:
    if not line.startswith("CSV,"):
        return None

    parts = line.split(",")
    if len(parts) != 15:
        return None

    return {
        "source_t_ms": parts[1],
        "seq": parts[2],
        "ax": parts[3],
        "ay": parts[4],
        "az": parts[5],
        "gx": parts[6],
        "gy": parts[7],
        "gz": parts[8],
        "imu_status": parts[14],
    }


def parse_event_line(line: str) -> tuple[str, str] | None:
    if not line.startswith("CSV_EVENT,"):
        return None

    parts = line.split(",")
    if len(parts) < 3:
        return None

    return parts[1], parts[2]


def countdown(seconds: int) -> None:
    for remaining in range(seconds, 0, -1):
        print(f"Recording starts in {remaining}...")
        time.sleep(1)


def format_live_sample(label: str, trial: int, parsed: dict[str, str]) -> str:
    trial_text = f" trial={trial}" if trial > 0 else ""
    return (
        f"DATA {label}{trial_text} seq={parsed['seq']} "
        f"acc=({parsed['ax']},{parsed['ay']},{parsed['az']}) "
        f"gyro=({parsed['gx']},{parsed['gy']},{parsed['gz']}) "
        f"status={parsed['imu_status']}"
    )


def record(args: argparse.Namespace) -> Path:
    label = safe_name(args.label)
    session = args.session or f"{datetime.now().strftime('%Y%m%d_%H%M%S')}_{label}"
    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    out_path = out_dir / f"{safe_name(session)}.csv"

    if args.warmup > 0:
        countdown(args.warmup)

    print(f"Opening {args.port} @ {args.baud}...")
    print(f"Label: {label}")
    print(f"Output: {out_path}")
    print("Only IMU fields from lines starting with CSV, are recorded. Press Ctrl+C to stop early.")
    if args.data_every > 0:
        print(f"Live data: printing every {args.data_every} recorded sample(s).")

    sample_count = 0
    ignored_csv = 0
    start = time.monotonic()
    last_report = start
    trial = 0
    trial_state = "record"
    next_trial_change = start

    if args.trials > 0:
        trial_state = "waiting"
        print(
            f"Trial mode: {args.trials} trials, "
            f"{args.rest_duration:.1f}s REST then {args.trial_duration:.1f}s RECORD."
        )
        print("Receiver IMU capture starts automatically after BLE connects.")
        print("Move only during RECORD.")

    with serial.Serial(args.port, args.baud, timeout=0.5) as ser:
        ser.reset_input_buffer()
        with out_path.open("w", newline="", encoding="utf-8") as fp:
            writer = csv.DictWriter(fp, fieldnames=FIELDNAMES)
            writer.writeheader()

            while True:
                now = time.monotonic()
                if args.trials <= 0 and args.duration > 0 and now - start >= args.duration:
                    break
                if args.max_samples > 0 and sample_count >= args.max_samples:
                    break

                if args.trials > 0:
                    if trial_state == "rest" and now >= next_trial_change:
                        trial += 1
                        trial_state = "record"
                        next_trial_change = now + args.trial_duration
                        print(f"\aRECORD trial {trial}/{args.trials}")
                    elif trial_state == "record" and now >= next_trial_change:
                        if trial >= args.trials:
                            break
                        trial_state = "rest"
                        next_trial_change = now + args.rest_duration
                        print(f"REST before trial {trial + 1}/{args.trials}")

                raw = ser.readline()
                if not raw:
                    continue

                line = raw.decode("utf-8", errors="ignore").strip()
                event = parse_event_line(line)
                if event is not None:
                    event_name, event_value = event
                    print(line)
                    if (args.trials > 0 and trial_state == "waiting" and
                            event_name == "capture" and event_value == "on"):
                        trial_state = "rest"
                        next_trial_change = time.monotonic() + args.rest_duration
                        print(f"REST before trial 1/{args.trials}")
                    if (args.stop_on_capture_stop and sample_count > 0 and
                            event_name == "capture" and event_value == "off"):
                        break
                    continue

                parsed = parse_csv_line(line)
                if parsed is None:
                    if line.startswith("CSV,"):
                        ignored_csv += 1
                    if args.echo and line:
                        print(line)
                    continue

                if args.trials > 0 and trial_state == "waiting":
                    trial_state = "rest"
                    next_trial_change = time.monotonic() + args.rest_duration
                    print(f"REST before trial 1/{args.trials}")

                if args.trials > 0 and trial_state != "record":
                    continue

                host_dt = datetime.now()
                row = {
                    "session": session,
                    "label": label,
                    "trial": str(trial) if args.trials > 0 else "",
                    "host_time_iso": host_dt.isoformat(timespec="milliseconds"),
                    "host_time_ms": str(int(time.time() * 1000)),
                    **parsed,
                }
                writer.writerow(row)
                sample_count += 1
                if args.data_every > 0 and sample_count % args.data_every == 0:
                    print(format_live_sample(label, trial, parsed))

                if now - last_report >= 2.0:
                    elapsed = max(now - start, 0.001)
                    if args.trials > 0:
                        print(f"{sample_count} samples, trial {trial}/{args.trials}")
                    else:
                        print(f"{sample_count} samples, {sample_count / elapsed:.1f} Hz")
                    last_report = now

    elapsed = max(time.monotonic() - start, 0.001)
    print(f"Done: {sample_count} samples in {elapsed:.1f}s ({sample_count / elapsed:.1f} Hz)")
    if ignored_csv:
        print(f"Ignored malformed CSV lines: {ignored_csv}")
    return out_path


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Record labeled IMU-only NanoEdge training CSV from ESP receiver logs."
    )
    parser.add_argument("--port", help="Receiver ESP serial port, for example COM7.")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--label", choices=KNOWN_LABELS, help="Label for this recording.")
    parser.add_argument("--duration", type=float, default=30.0, help="Seconds to record. Use 0 for unlimited.")
    parser.add_argument("--max-samples", type=int, default=0, help="Stop after this many samples. 0 disables it.")
    parser.add_argument("--trials", type=int, default=0,
                        help="Record fixed action trials with rest intervals. 0 disables trial mode.")
    parser.add_argument("--trial-duration", type=float, default=1.6,
                        help="Seconds to record each trial when --trials is used.")
    parser.add_argument("--rest-duration", type=float, default=1.0,
                        help="Seconds to rest before each trial when --trials is used.")
    parser.add_argument("--warmup", type=int, default=3, help="Countdown seconds before opening the port.")
    parser.add_argument("--session", help="Optional session name. Defaults to timestamp_label.")
    parser.add_argument("--out-dir", default=str(DEFAULT_OUT_DIR), help="Output directory.")
    parser.add_argument("--echo", action="store_true", help="Also print non-CSV receiver log lines.")
    parser.add_argument("--data-every", type=int, default=5,
                        help="Print one live IMU data line every N recorded samples. 0 disables live data.")
    parser.add_argument("--stop-on-capture-stop", action="store_true",
                        help="Legacy option: exit after CSV_EVENT,capture,off and at least one sample was saved.")
    parser.add_argument("--list-ports", action="store_true", help="List serial ports and exit.")
    return parser


def main() -> int:
    parser = build_parser()
    args = parser.parse_args()

    if args.list_ports:
        list_serial_ports()
        return 0

    if not args.port:
        list_serial_ports()
        parser.error("--port is required")

    if not args.label:
        print("Known labels:")
        for label in KNOWN_LABELS:
            print(f"  {label}")
        parser.error("--label is required")

    try:
        record(args)
    except KeyboardInterrupt:
        print("\nStopped by user.")
    except serial.SerialException as exc:
        print(f"Serial error: {exc}")
        return 1

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
