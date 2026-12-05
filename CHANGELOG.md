# Changelog

## Unreleased

Changed:
- The LFO divisions are sorted by length, from 4 bars to 1/32. Sessions and presets from 0.1.0 load with the same divisions. **Host automation of an LFO Division is not converted:** after the update it selects other divisions. Redraw such automation.

Docs:
- README: how to send MIDI notes to Wave Rider in Ableton Live.

## 0.1.0

First public pre-release.

- Sliding-window least-squares polynomial fit (degree 0–8, window 0.1–50 ms) of the incoming sound, with click-free changes of degree and window.
- Four evaluation slots. Each reads the fit in the past or the future (in ms, or in cycles of the held MIDI note), places the result earlier or later in the output, and has its own level, ceiling (Hard or Log) and polarity.
- Modulation: two LFOs (tempo sync, locked to the song position, phase, note restart), an ADSR envelope and monophonic MIDI note tracking with glide. They move each slot's read position and inject offset.
- Tone: two shapers with drive and grit (Bias, Foldback, Bit Crush), an optional hard clip, Residual mode, dry/wet mix.
- Lookback (0, 5 or 20 ms latency) for placing results in the past.
- Scope with the fit and the slot positions.
- Randomiser by group and slot, with undo.
- Presets: 23 factory presets, user presets in `~/Documents/Wave Rider/Presets` shared by all formats, with Save, Save As, Rename, Delete, Import and Export. Preset loads dip to silence and back without clicks.
- Formats: VST3, AU, CLAP and Standalone, for Linux, macOS and Windows.

Known limits:
- macOS builds are not yet tested on real hardware.
- No AUv3 yet.
- Installers are not code-signed.
