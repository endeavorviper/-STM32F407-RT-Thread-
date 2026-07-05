#!/usr/bin/env python3
"""Static triage checks for the STM32F407 RT-Thread gesture HID project."""

from __future__ import annotations

import argparse
import os
import re
from pathlib import Path


TEXT_SUFFIXES = {
    ".c",
    ".h",
    ".cpp",
    ".hpp",
    ".s",
    ".S",
    ".ld",
    ".mk",
    ".txt",
    ".md",
    ".ini",
    ".config",
    ".uvprojx",
    ".uvoptx",
    ".json",
    ".yaml",
    ".yml",
}


CHECKS = [
    ("RT-Thread API", re.compile(r"\brt_(thread|mq|sem|event|ringbuffer|device)\b")),
    ("USB HID mouse", re.compile(r"\b(HID|hid).*(mouse|MOUSE)|mouse.*(report|REPORT)")),
    ("Release-all safety", re.compile(r"release_all|button[s]?\s*=\s*0|HID_MOUSE_RELEASE", re.I)),
    ("NanoEdge AI", re.compile(r"NanoEdgeAI|neai_|libneai|NEAI", re.I)),
    ("Gesture FSM", re.compile(r"gesture.*fsm|fsm.*gesture|stable_count|cooldown|hysteresis", re.I)),
    ("Glove protocol magic", re.compile(r"magic|GLOVE_PROTO|frame_header|sync", re.I)),
    ("Sequence tracking", re.compile(r"sequence|seq(_|uence)?|packet_id", re.I)),
    ("Timestamp tracking", re.compile(r"timestamp|time_ms|tick_ms|sample_time", re.I)),
    ("CRC check", re.compile(r"crc16|crc_16|checksum", re.I)),
    ("BLE module link", re.compile(r"\bBLE\b|bluetooth|uart.*ble|spi.*ble", re.I)),
    ("FPU/float ABI clue", re.compile(r"mfloat-abi|mfpu|fpv4-sp-d16|FPU|hardfp|softfp", re.I)),
]


def iter_text_files(root: Path):
    for dirpath, dirnames, filenames in os.walk(root):
        path = Path(dirpath)
        dirnames[:] = [d for d in dirnames if d not in {".git", "build", "Debug", "Release", "__pycache__"}]
        for name in filenames:
            file_path = path / name
            if file_path.suffix in TEXT_SUFFIXES or name in {"SConstruct", "Kconfig", "rtconfig.h"}:
                yield file_path


def read_text(path: Path) -> str:
    for encoding in ("utf-8", "utf-8-sig", "gb18030", "latin-1"):
        try:
            return path.read_text(encoding=encoding, errors="strict")
        except UnicodeDecodeError:
            continue
    return path.read_text(encoding="latin-1", errors="ignore")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("project_root", type=Path)
    args = parser.parse_args()

    root = args.project_root.resolve()
    if not root.exists():
        parser.error(f"project root does not exist: {root}")

    hits = {label: [] for label, _ in CHECKS}
    scanned = 0

    for file_path in iter_text_files(root):
        scanned += 1
        try:
            text = read_text(file_path)
        except OSError as exc:
            print(f"WARN unreadable: {file_path} ({exc})")
            continue
        rel = file_path.relative_to(root)
        for label, pattern in CHECKS:
            if pattern.search(text):
                hits[label].append(str(rel))

    print(f"Scanned text files: {scanned}")
    print()
    for label, paths in hits.items():
        status = "OK" if paths else "MISSING"
        print(f"[{status}] {label}")
        for path in paths[:5]:
            print(f"  - {path}")
        if len(paths) > 5:
            print(f"  ... {len(paths) - 5} more")
    print()
    print("Interpretation: this is a static triage scan. Confirm behavior with build, replay, and hardware tests.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
