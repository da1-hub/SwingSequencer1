# SwingSequencer — Creative Brief

## Hook
A MIDI grid sequencer where swing is a force, not a grid offset. Displace notes in continuous time using asymmetric curves anchored at any point in the bar — ten independent swing groups, each with its own character.

## Description
SwingSequencer is a MIDI Effect plugin built around a piano-roll grid where **swing operates in normalized time coordinates**. Notes are stored as fractional positions (0.0–1.0 of the loop length), so changing the grid division never moves existing notes — the gridlines redraw but the music stays put.

The core innovation is **asymmetric swing with an anchor point**. Each of 10 color-coded groups (A–J) has:
- A **swing amount** that displaces notes left or right
- An **anchor position** — the fulcrum of the swing curve
- **Left curve** and **right curve** multipliers that independently shape how displacement scales away from the anchor
- An optional **alternating mode** (in&out / out&in) that flips direction on even/odd notes

The UI is a full-height scrollable 88-key piano roll with DAW-synced playback, pencil/lasso tools, undo/redo, snap-to-grid, loop wrapping, and 9 per-group presets (straight, light, hard, shuffle, push, pull, drunk, in&out, out&in).

## Target Users
Producers and composers who want humanized, groove-forward MIDI sequencing with precise control over swing character — not just a shuffle percentage.
