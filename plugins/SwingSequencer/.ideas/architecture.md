# SwingSequencer — Architecture

## Layer Split

### C++ Side (PluginProcessor + PluginEditor)
- Holds authoritative note array and group params (shared state)
- `processBlock`: reads DAW playhead, applies swing math, fires MIDI
- `PluginEditor`: hosts WebBrowserComponent, bridges JS↔C++ state

### JS/HTML Side (Design/index.html)
- Full piano-roll UI: draw, lasso, resize, undo, presets
- Sends state to C++ via JUCE native event bridge after every edit
- Receives playhead position from C++ for live playhead cursor

## Data Flow

```
User edits notes/params
  → JS updateUI() fires
    → window.__JUCE__.backend.emitEvent('stateUpdate', { notes, groups, bars, anchorOff })
      → PluginProcessor::applyStateFromJS() copies into audio-thread state

DAW plays back
  → PluginProcessor::processBlock() fires
    → reads playhead position
    → for each note: applySwing() → MIDI note-on/off
    → if timer tick: PluginEditor sends { loopT, isPlaying, bpm } to JS
      → JS moves playhead cursor on canvas
```

## Thread Safety
- `juce::SpinLock stateLock` protects `notes[]`, `groups[]`, `bars`, `anchorOff`
- Audio thread: `SpinLock::ScopedTryLockType` — never blocks; skips block on contention
- Message thread (JS callback): `SpinLock::ScopedLockType` — brief copy only

## Swing Math (normalized time domain)

```
Reference grid width: GW_REF = 602.0 (pixels from UI prototype)

applySwing(t, groupIdx):
  g = groups[groupIdx]
  if g.sw == 0: return t
  swNorm = g.sw / GW_REF          // px → normalized time fraction

  if anchorOff: return t + swNorm  // uniform offset

  ancT = g.anc / 100.0
  d    = t - ancT
  lm   = 1.0 + g.lc
  rm   = 1.0 + g.rc

  if alt == inout/outin:
    isEven = noteIndex % 2 == 0
    inward = (alt==inout ? isEven : !isEven)
    if inward:
      return d > 0 ? t - swNorm*lm*(d/0.5) : t + swNorm*rm*(|d|/0.5)
    else:
      return d > 0 ? t + swNorm*rm*(d/0.5) : t - swNorm*lm*(|d|/0.5)

  // standard:
  return d < 0 ? t + swNorm*lm*(|d|/0.5) : t + swNorm*rm*(d/0.5)
```

## processBlock Algorithm

```
1. Get playhead → bail if not playing
2. Compute loopT = fmod(ppqPos, loopLenBeats) / loopLenBeats  [0..1]
3. blockDurT = blockSize / samplesPerLoop
4. Sort notes by t
5. For each note:
   a. swungT = applySwing(note.t, note.group)
   b. if swungT in [loopT, loopT+blockDurT): fire note-on at sample offset
   c. noteOffT = swungT + note.dur
   d. if noteOffT in [loopT, loopT+blockDurT): fire note-off at sample offset
6. Handle loop wrap: notes near boundary may fire on both sides
```

## Files

```
plugins/SwingSequencer/
├── .ideas/               ← specs (this file)
├── Design/
│   └── index.html        ← full WebView UI (HTML+CSS+JS, inline, JUCE-bridged)
├── Source/
│   ├── PluginProcessor.h
│   ├── PluginProcessor.cpp
│   ├── PluginEditor.h
│   └── PluginEditor.cpp
├── CMakeLists.txt
└── status.json
```
