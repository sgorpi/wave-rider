# Changelog

## Unreleased

Changed:
- The LFO divisions are sorted by length, from 4 bars to 1/32. Sessions and presets from 0.1.0 load with the same divisions. **Host automation of an LFO Division is not converted:** after the update it selects other divisions. Redraw such automation.
- Foldback is gentler. The threshold now follows the drive, so drive no longer multiplies the folds: it saturates the folded signal. The number of folds rises evenly with the amount, from none at 0 % to a full-scale peak folded about four times at 100 %. **Sessions and presets that use Foldback sound different.** The factory preset Fold Tide has a quarter of its old Grit (10 %), which sounds close to before.
- Slot positions have half the range: −25 .. +25 ms, and −2 .. +2 cycles in Note mode. 100 % position modulation depth is now 25 ms or 2 cycles. Sessions and presets from 0.1.0 are converted and move the same way, except that a depth above 50 % becomes 100 % and reaches less far, and a position outside the new range is clamped. **Host automation of a slot's Position, Cycles or depths is not converted.**

Added:
- Level comp, per slot (`slotNLevelComp`): turns a slot down as its Position (or Cycles) is set farther outside the window, where the fit gains tens of dB. Half of that gain is taken off, so some boost and clipping stays. The LFO and envelope modulation still swing the level. Off by default.

- Peak comp (`peakCompDb`, 0 .. −12 dB): a bell cut at the resonance peak that the fit puts into every slot reading at or beyond the newest sample. It follows Degree and Window, and the setting is by how much the peak goes down. Off (0 dB) by default.

Fixed:
- Fast changes of the Pre-filter no longer click in slots that read far beyond the window at a high degree. The cutoff now glides without corners, the filter follows it every sample, and the 18–20 kHz fade is an S-curve. The Pre-filter sounds the same when it is not moving.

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
