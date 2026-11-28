# Changelog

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
