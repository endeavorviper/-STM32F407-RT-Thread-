#!/usr/bin/env python3
"""Prepare IMU-only fixed windows for NanoEdge AI classification.

Input files are the raw CSV files produced by record_receiver_csv.py.
The main debug/export CSV has one window per row:

    label,f000,f001,...

By default each sample is flattened in sample-major order:

    ax,ay,az,gx,gy,gz, ax,ay,az,gx,gy,gz, ...

The NanoEdge import files are also split by class, with one numeric-only file
per label and no header. That layout matches NanoEdge Studio's "Add signals"
file import flow.
"""

from __future__ import annotations

import argparse
import csv
import json
from collections import Counter, defaultdict
from dataclasses import dataclass
from datetime import datetime
from pathlib import Path


PROJECT_ROOT = Path(__file__).resolve().parents[1]
DEFAULT_RAW_DIR = PROJECT_ROOT / "data" / "raw"
DEFAULT_OUT_DIR = PROJECT_ROOT / "data" / "processed"

FEATURE_COLUMNS = ["ax", "ay", "az", "gx", "gy", "gz"]
POSTURE_FOR_LABEL = {
    "idle_horizontal": "horizontal",
    "move_horizontal": "horizontal",
    "idle_vertical": "vertical",
    "move_vertical": "vertical",
}
TRANSITION_LABELS = {"transition_h2v", "transition_v2h", "transition_any"}


@dataclass(frozen=True)
class Window:
    label: str
    values: list[float]
    meta: dict[str, str]


def numeric(row: dict[str, str], key: str) -> int:
    return int(row[key])


def scaled_values(row: dict[str, str], scale: str) -> list[float]:
    values = [float(numeric(row, key)) for key in FEATURE_COLUMNS]
    if scale == "raw":
        return values

    # Current firmware values are mg-like accel and dps*10-like gyro.
    return [
        values[0] / 1000.0,
        values[1] / 1000.0,
        values[2] / 1000.0,
        values[3] / 10.0,
        values[4] / 10.0,
        values[5] / 10.0,
    ]


def flatten(rows: list[dict[str, str]], scale: str, layout: str) -> list[float]:
    if layout == "sample_major":
        values: list[float] = []
        for row in rows:
            values.extend(scaled_values(row, scale))
        return values

    channel_values: list[float] = []
    per_sample = [scaled_values(row, scale) for row in rows]
    for channel_index in range(len(FEATURE_COLUMNS)):
        channel_values.extend(sample[channel_index] for sample in per_sample)
    return channel_values


def load_rows(path: Path) -> list[dict[str, str]]:
    with path.open(newline="", encoding="utf-8") as fp:
        rows = list(csv.DictReader(fp))

    missing = [column for column in ["label", "trial", "source_t_ms", "seq", *FEATURE_COLUMNS, "imu_status"]
               if rows and column not in rows[0]]
    if missing:
        raise ValueError(f"{path} missing columns: {', '.join(missing)}")

    for index, row in enumerate(rows):
        row["_source_file"] = path.name
        row["_row_index"] = str(index)
    return rows


def segment_rows(rows: list[dict[str, str]]) -> dict[tuple[str, str, str, str], list[dict[str, str]]]:
    segments: dict[tuple[str, str, str, str], list[dict[str, str]]] = defaultdict(list)
    for row in rows:
        session = row.get("session", "")
        label = row["label"]
        trial = row.get("trial", "")
        source_file = row["_source_file"]
        key = (source_file, session, label, trial)
        segments[key].append(row)
    return segments


def max_source_gap_ms(rows: list[dict[str, str]]) -> int:
    times = [numeric(row, "source_t_ms") for row in rows]
    if len(times) < 2:
        return 0
    return max(max(0, b - a) for a, b in zip(times, times[1:]))


def should_keep_window(label: str, statuses: Counter[str], args: argparse.Namespace) -> tuple[bool, str]:
    if not statuses:
        return False, "empty_status"

    if label in TRANSITION_LABELS:
        if args.transition_require_both and len(statuses) < 2:
            return False, "transition_single_status"
        return True, "ok"

    expected = POSTURE_FOR_LABEL.get(label)
    if expected and args.require_label_posture and statuses.most_common(1)[0][0] != expected:
        return False, f"dominant_status_not_{expected}"

    return True, "ok"


def make_windows(rows: list[dict[str, str]], args: argparse.Namespace) -> tuple[list[Window], Counter[str]]:
    windows: list[Window] = []
    rejects: Counter[str] = Counter()
    segments = segment_rows(rows)

    for key in sorted(segments):
        source_file, session, label, trial = key
        segment = segments[key]
        if len(segment) < args.window_size:
            rejects["segment_too_short"] += 1
            continue

        window_index = 0
        for start in range(0, len(segment) - args.window_size + 1, args.stride):
            frame = segment[start:start + args.window_size]
            gap = max_source_gap_ms(frame)
            if args.max_source_gap_ms > 0 and gap > args.max_source_gap_ms:
                rejects["source_gap_too_large"] += 1
                continue

            statuses = Counter(row["imu_status"] for row in frame)
            keep, reason = should_keep_window(label, statuses, args)
            if not keep:
                rejects[reason] += 1
                continue

            status_changes = sum(
                1 for previous, current in zip(frame, frame[1:])
                if previous["imu_status"] != current["imu_status"]
            )
            dominant_status, dominant_count = statuses.most_common(1)[0]
            meta = {
                "label": label,
                "session": session,
                "source_file": source_file,
                "trial": trial,
                "window_index": str(window_index),
                "start_row": frame[0]["_row_index"],
                "end_row": frame[-1]["_row_index"],
                "start_source_t_ms": frame[0]["source_t_ms"],
                "end_source_t_ms": frame[-1]["source_t_ms"],
                "start_seq": frame[0]["seq"],
                "end_seq": frame[-1]["seq"],
                "dominant_status": dominant_status,
                "dominant_status_count": str(dominant_count),
                "status_changes": str(status_changes),
                "status_mix": ";".join(f"{name}:{count}" for name, count in sorted(statuses.items())),
                "max_source_gap_ms": str(gap),
            }
            windows.append(Window(label=label, values=flatten(frame, args.scale, args.layout), meta=meta))
            window_index += 1

    return windows, rejects


def feature_names(window_size: int, layout: str) -> list[str]:
    if layout == "sample_major":
        return [
            f"s{sample:02d}_{channel}"
            for sample in range(window_size)
            for channel in FEATURE_COLUMNS
        ]

    return [
        f"{channel}_s{sample:02d}"
        for channel in FEATURE_COLUMNS
        for sample in range(window_size)
    ]


def write_outputs(windows: list[Window], rejects: Counter[str], args: argparse.Namespace) -> dict[str, object]:
    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    suffix = f"w{args.window_size}_s{args.stride}_{args.scale}_{args.layout}"
    nanoedge_path = out_dir / f"nanoedge_windows_{suffix}.csv"
    debug_path = out_dir / f"nanoedge_windows_{suffix}_debug.csv"
    summary_path = out_dir / f"nanoedge_windows_{suffix}_summary.json"
    class_dir = out_dir / f"nanoedge_import_{suffix}"

    features = feature_names(args.window_size, args.layout)
    with nanoedge_path.open("w", newline="", encoding="utf-8") as fp:
        writer = csv.writer(fp)
        writer.writerow(["label", *features])
        for window in windows:
            writer.writerow([window.label, *[f"{value:.6g}" for value in window.values]])

    meta_fields = [
        "label",
        "session",
        "source_file",
        "trial",
        "window_index",
        "start_row",
        "end_row",
        "start_source_t_ms",
        "end_source_t_ms",
        "start_seq",
        "end_seq",
        "dominant_status",
        "dominant_status_count",
        "status_changes",
        "status_mix",
        "max_source_gap_ms",
    ]
    with debug_path.open("w", newline="", encoding="utf-8") as fp:
        writer = csv.DictWriter(fp, fieldnames=[*meta_fields, *features])
        writer.writeheader()
        for window in windows:
            row = dict(window.meta)
            row.update({name: f"{value:.6g}" for name, value in zip(features, window.values)})
            writer.writerow(row)

    class_files: dict[str, str] = {}
    class_counts: Counter[str] = Counter()
    if args.write_class_files:
        class_dir.mkdir(parents=True, exist_ok=True)
        grouped: dict[str, list[Window]] = defaultdict(list)
        for window in windows:
            grouped[window.label].append(window)

        delimiter = " " if args.class_delimiter == "space" else ","
        for label, label_windows in sorted(grouped.items()):
            class_path = class_dir / f"{label}.csv"
            with class_path.open("w", newline="", encoding="utf-8") as fp:
                writer = csv.writer(fp, delimiter=delimiter, lineterminator="\n")
                for window in label_windows:
                    writer.writerow([f"{value:.6g}" for value in window.values])
            class_files[label] = str(class_path)
            class_counts[label] = len(label_windows)

    label_counts = Counter(window.label for window in windows)
    source_counts = Counter(window.meta["source_file"] for window in windows)
    summary: dict[str, object] = {
        "created_at": datetime.now().isoformat(timespec="seconds"),
        "raw_dir": str(Path(args.raw_dir).resolve()),
        "window_size": args.window_size,
        "stride": args.stride,
        "scale": args.scale,
        "layout": args.layout,
        "features_per_window": len(features),
        "windows_total": len(windows),
        "label_counts": dict(sorted(label_counts.items())),
        "source_file_counts": dict(sorted(source_counts.items())),
        "reject_counts": dict(sorted(rejects.items())),
        "nanoedge_csv": str(nanoedge_path),
        "debug_csv": str(debug_path),
        "class_import_dir": str(class_dir) if args.write_class_files else "",
        "class_import_files": class_files,
        "class_import_counts": dict(sorted(class_counts.items())),
        "class_import_separator": args.class_delimiter if args.write_class_files else "",
    }
    with summary_path.open("w", encoding="utf-8") as fp:
        json.dump(summary, fp, ensure_ascii=False, indent=2)
        fp.write("\n")

    return summary


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="Create fixed IMU windows for NanoEdge AI Studio.")
    parser.add_argument("--raw-dir", default=str(DEFAULT_RAW_DIR), help="Directory containing raw labeled CSV files.")
    parser.add_argument("--out-dir", default=str(DEFAULT_OUT_DIR), help="Directory for processed output files.")
    parser.add_argument("--window-size", type=int, default=16, help="Samples per inference window.")
    parser.add_argument("--stride", type=int, default=4, help="Samples between adjacent windows.")
    parser.add_argument("--scale", choices=["physical", "raw"], default="physical",
                        help="physical: accel/1000 and gyro/10; raw: original integer values.")
    parser.add_argument("--layout", choices=["sample_major", "channel_major"], default="sample_major")
    parser.add_argument("--max-source-gap-ms", type=int, default=120,
                        help="Reject windows with larger source timestamp gaps. Use 0 to disable.")
    parser.add_argument("--transition-require-both", action=argparse.BooleanOptionalAction, default=True,
                        help="Require transition windows to contain both horizontal and vertical statuses.")
    parser.add_argument("--require-label-posture", action=argparse.BooleanOptionalAction, default=True,
                        help="Require idle/move windows to match the posture implied by the label.")
    parser.add_argument("--write-class-files", action=argparse.BooleanOptionalAction, default=True,
                        help="Write one numeric-only NanoEdge import file per label.")
    parser.add_argument("--class-delimiter", choices=["space", "comma"], default="space",
                        help="Separator used in per-class NanoEdge import files.")
    return parser


def main() -> int:
    args = build_parser().parse_args()
    if args.window_size <= 0:
        raise SystemExit("--window-size must be positive")
    if args.stride <= 0:
        raise SystemExit("--stride must be positive")

    raw_dir = Path(args.raw_dir)
    paths = sorted(raw_dir.glob("*.csv"))
    if not paths:
        raise SystemExit(f"No CSV files found in {raw_dir}")

    rows: list[dict[str, str]] = []
    for path in paths:
        rows.extend(load_rows(path))

    windows, rejects = make_windows(rows, args)
    if not windows:
        raise SystemExit("No windows were produced; check window size, stride, and filters.")

    summary = write_outputs(windows, rejects, args)
    print("Generated NanoEdge window dataset")
    print(f"  windows: {summary['windows_total']}")
    print(f"  features/window: {summary['features_per_window']}")
    print(f"  label_counts: {summary['label_counts']}")
    print(f"  reject_counts: {summary['reject_counts']}")
    print(f"  nanoedge_csv: {summary['nanoedge_csv']}")
    print(f"  debug_csv: {summary['debug_csv']}")
    if summary.get("class_import_dir"):
        print(f"  class_import_dir: {summary['class_import_dir']}")
        print(f"  class_import_counts: {summary['class_import_counts']}")
    print(f"  summary_json: {Path(summary['nanoedge_csv']).with_name(Path(summary['nanoedge_csv']).stem + '_summary.json')}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
