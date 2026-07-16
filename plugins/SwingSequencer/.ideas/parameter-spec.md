# SwingSequencer — Parameter Spec

## Per-Group Parameters (× 10 groups A–J)

| ID | Name | Type | Range | Default | Unit | Notes |
|:---|:-----|:-----|:------|:--------|:-----|:------|
| `sw_A`..`sw_J` | Swing | Float | -60..+60 | 0 | px (normalized to loop width) | Displacement amount |
| `anc_A`..`anc_J` | Anchor | Float | 0..100 | 50 | % of loop width | Swing fulcrum position |
| `lc_A`..`lc_J` | Left Curve | Float | -4..+4 | 0 | multiplier | Curve shape left of anchor |
| `rc_A`..`rc_J` | Right Curve | Float | -4..+4 | 0 | multiplier | Curve shape right of anchor |
| `str_A`..`str_J` | Preset Strength | Float | 0..100 | 100 | % | Blends preset toward neutral |
| `alt_A`..`alt_J` | Alt Mode | Enum | 0=none, 1=inout, 2=outin | 0 | — | Alternating direction mode |

## Global Parameters

| ID | Name | Type | Range | Default | Notes |
|:---|:-----|:-----|:------|:--------|:------|
| `bars` | Bar Count | Int | 1..8 | 2 | Loop length in bars |
| `anchor_off` | Anchor Mode | Bool | 0/1 | 1 (off) | When off: uniform swing offset |
| `grid_div` | Grid Division | Enum | 1/2,1/4,1/8,1/16,1/32,1/64 | 1/8 | Display/snap grid |
| `row_height` | Row Height | Enum | 12,16,22 | 16 | px: S/M/L |
| `snap_on` | Snap to Grid | Bool | 0/1 | 1 | — |
| `loop_on` | Loop | Bool | 0/1 | 0 | — |
| `daw_link` | DAW Link | Bool | 0/1 | 0 | Sync to DAW transport |

## Note Data Model (stored in plugin state, not JUCE parameters)

```
{
  t:     0.0..1.0   — start time as fraction of total loop length
  dur:   0.0..1.0   — duration as fraction of total loop length
  pitch: 21..108    — MIDI note number (A0=21, C8=108, full 88-key range)
  vel:   1..127     — velocity
  group: 'A'..'J' or 'none'  — swing group assignment
}
```

## Swing Group Colors

| Group | Color |
|:------|:------|
| A | #1D9E75 |
| B | #BA7517 |
| C | #534AB7 |
| D | #D85A30 |
| E | #D4537E |
| F | #378ADD |
| G | #639922 |
| H | #9B3DBF |
| I | #C4992A |
| J | #1F8FA6 |

## Built-in Presets (per group)

| Name | sw | anc | lc | rc | alt |
|:-----|:---|:----|:---|:---|:----|
| straight | 0 | 50 | 0 | 0 | none |
| light | 12 | 50 | 0 | 0 | none |
| hard | 32 | 50 | 0 | 0 | none |
| shuffle | 28 | 50 | 1 | -0.5 | none |
| push | -18 | 30 | 0.5 | -0.25 | none |
| pull | 20 | 70 | -0.5 | 1 | none |
| drunk | 15 | 40 | 0.8 | 2 | none |
| inout | 28 | 50 | 0 | 0 | inout |
| outin | 28 | 50 | 0 | 0 | outin |
