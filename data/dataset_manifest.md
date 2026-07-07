# BMI270 IMU Dataset Manifest

Collection date: 2026-07-07

Purpose: first IMU-only dataset for wrist-mounted air-mouse mode recognition.
Pressure/click gestures are intentionally excluded from this dataset.

## Raw Files

| Label | File | Rows | Trials | IMU status coverage | Notes |
|---|---|---:|---:|---|---|
| idle_horizontal | raw/20260707_100826_idle_horizontal.csv | 601 | 0 | horizontal 601 | Good still horizontal baseline. |
| move_horizontal | raw/20260707_101019_move_horizontal.csv | 491 | 20 | horizontal 491 | Good horizontal movement set. |
| idle_vertical | raw/20260707_101504_idle_vertical.csv | 601 | 0 | vertical 601 | Good still vertical baseline. |
| move_vertical | raw/20260707_101637_move_vertical.csv | 489 | 20 | vertical 489 | Good vertical movement set; user noticed high cursor latency during capture. |
| transition_h2v | raw/20260707_101955_transition_h2v.csv | 243 | 10 | horizontal 122, vertical 121 | Good; all 10 trials include both states. |
| transition_v2h | raw/20260707_102201_transition_v2h.csv | 244 | 10 | vertical 184, horizontal 60 | Usable; 9/10 trials include both states, trial 1 stayed vertical. |

## Label Meaning

| Label | Meaning |
|---|---|
| idle_horizontal | Hand/IMU in horizontal cursor mode, intentionally still. |
| move_horizontal | Horizontal cursor mode, intentional left/right wrist rotation movement. |
| idle_vertical | Hand/IMU in vertical cursor mode, intentionally still. |
| move_vertical | Vertical cursor mode, intentional up/down wrist rotation movement. |
| transition_h2v | Rotate posture from horizontal mode to vertical mode. |
| transition_v2h | Rotate posture from vertical mode back to horizontal mode. |

## Windowing Baseline

Recommended first NanoEdge import export:

```powershell
python C:\Users\li\Desktop\mouse\tools\prepare_nanoedge_windows.py --window-size 16 --stride 4
```

Rationale:

- Receiver data is about 20 Hz.
- NanoEdge Studio expects each signal line to use a constant power-of-two buffer length.
- 16 samples is about 0.8 s of signal history.
- Stride 4 emits a new classification window about every 0.2 s.
- 32-sample windows are not a good first choice here because transition trials only contain about 24 recorded samples.

Default export uses physical-ish units:

- accelerometer channels: raw value / 1000.0
- gyroscope channels: raw value / 10.0

The firmware-side NanoEdge inference path must feed the same channel order and scaling:

```text
ax, ay, az, gx, gy, gz per sample, repeated for each sample in the window
```

NanoEdge Studio import files are generated in one file per class:

```text
data/processed/nanoedge_import_w16_s4_physical_sample_major/
```

Each file is numeric-only, has no header, and contains one 16-sample signal window per line.
