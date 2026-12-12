# Changelog

## 0.3.0

Sessions and presets from 0.2.0 load unchanged and sound the same.

Added:
- Ten factory presets: 303 chorus crackle, 909 tail static, Fart in a can, Kick crusher, Kick italo, Kick jumpy, Kick rider, Nervous Note, Note overtone and Plucker.
- Scope view **Off**: no scope data is taken and nothing is redrawn, which saves CPU. The large scope closes and cannot open while the scope is off.
- **Fine drag**: hold Cmd (macOS) or Ctrl (Windows, Linux), or Shift, while dragging a knob: it moves ten times slower. Pressing or releasing the key mid-drag does not make the knob jump.
- **Type a value**: click a knob's value, or Cmd/Ctrl or Shift + click the knob. Return or a click outside sets it, Escape cancels. A value out of range is clamped. Hz knobs read `k` (`1.5k` is 1500 Hz), here and in the host's own text entry.
- **Mouse wheel** on knobs and drop-downs: one clean step per notch in the knob's unit (for example 0.5 dB, 0.05 ms on Position, or a semitone on Hz and time knobs), a tenth of it with Cmd/Ctrl or Shift. See "Mouse and keys" in the README. Phase wraps round. A drop-down moves one item per notch; Lookback ignores the wheel. A scroll is one undo step in the host.

Changed:
- The scope's view menu sits at the strip's top left.
- Every knob shows one more decimal, in the editor and in the host (for example `-3.25 dB`, `0.125 ms`). Presets and sessions do not change.

Fixed:
- Linux: the setting that hides the MIDI routing steps is now stored in `~/.config/Wave Rider`, not in `~/Wave Rider`. The steps can show once more after the update.

Known limits:
- macOS builds are not yet tested on real hardware.
- No AUv3 yet.
- Installers are not code-signed.

## 0.2.0

Sessions and presets from 0.1.0 load in 0.2.0. Values whose meaning changed are converted (state version 2). Host automation is not converted: see the notes in bold.

Changed:
- The LFO divisions are sorted by length, from 4 bars to 1/32. Sessions and presets from 0.1.0 load with the same divisions. **Host automation of an LFO Division is not converted:** after the update it selects other divisions. Redraw such automation.
- Foldback is gentler. The threshold now follows the drive, so drive no longer multiplies the folds: it saturates the folded signal. The number of folds rises evenly with the amount, from none at 0 % to a full-scale peak folded about four times at 100 %. **Sessions and presets that use Foldback sound different.** The factory preset Fold Tide has a quarter of its old Grit (10 %), which sounds close to before.
- Slot positions have half the range: −25 .. +25 ms, and −2 .. +2 cycles in Note mode. 100 % position modulation depth is now 25 ms or 2 cycles. Sessions and presets from 0.1.0 are converted and move the same way, except that a depth above 50 % becomes 100 % and reaches less far, and a position outside the new range is clamped. **Host automation of a slot's Position, Cycles or depths is not converted.**
- **The AU is now a MIDI-controlled effect** (type `aumf` instead of `aufx`), so Logic can send it notes: load it in an instrument slot and feed the audio through the side-chain. Logic projects that used the 0.1.0 AU do not find it again; load it anew.
- **New editor layout**, smaller (1200 × 610) and on one page. The slots are rows of one matrix, so each control lines up across the slots, with the modulation depths as smaller knobs. Link is the chain between READ and INJECT. The randomiser's options open from ▾ (or a right click on Randomise) in a panel inside the editor. The scope sits under the global knobs and opens large over the modulation section. The editor scales from 75 % to 200 %; a saved size keeps its width.
- **Hard Clip is on by default** (at 0 dBFS), and on in every factory preset. Sessions keep their own setting; a new instance clips anything above full scale.
- Scope: the time axis follows how far the slots' modulation can reach, in 1-2-5 steps, so it stands still while an LFO sweeps; it shrinks only after 2 s. The slot markers move 30 times per second in every view; Rate sets only how often the Live wave redraws: every 2 seconds, or 1, 5 or 30 times per second. The default is Slow, once per second.

Added:
- Tame, per slot (`slotNTame`): turns a slot down as its Position (or Cycles) is set farther outside the window, where the fit gains tens of dB. Half of that gain is taken off, so some boost and clipping stays. The LFO and envelope modulation still swing the level. Off by default.
- Peak cut (`peakCutDb`, 0 .. −12 dB): a bell cut at the resonance peak that the fit puts into every slot reading at or beyond the newest sample. It follows Degree and Window, and the setting is by how much the peak goes down. Off (0 dB) by default.
- A second envelope (`env2AttackMs`, `env2DecayMs`, `env2Sustain`, `env2ReleaseMs`), set up as a pluck by default. Both envelopes start on every note. Each slot has an Env 2 depth for its position (`slotNEnv2Depth`) and its inject offset (`slotNInjectEnv2Depth`). The first envelope's controls are now named "Env 1".
- Envelope curves (`envCurve`, `env2Curve`): positive segments start fast and end slow, negative ones start slow. 0 is linear, as before.
- Slot level modulation: `slotNLevelLfo2Depth` and `slotNLevelEnv2Depth` turn a slot's level down with LFO 2 or envelope 2. Tremolo, a morph between two slots at +100 % and −100 %, or a slot that opens or ducks with each note. They never raise the level. A positive Env 2 level depth keeps the slot silent until a note arrives.
- A light next to NOTE flashes on every MIDI note that arrives.
- Scope view **Step**: how the fit follows a still step, at every degree. The menu on the scope strip picks Live or Step, for the strip and the large scope; the choice is saved with the session.
- In Live, Logic and FL Studio, the editor shows the steps to send MIDI notes to Wave Rider the first time it opens. "Got it" hides them for good on that computer.

Fixed:
- Fast changes of the Pre-filter no longer click in slots that read far beyond the window at a high degree. The cutoff now glides without corners, the filter follows it every sample, and the 18–20 kHz fade is an S-curve. The Pre-filter sounds the same when it is not moving.
- The scope's "window" label was drawn nearly invisible.

Docs:
- README: how to send MIDI notes to Wave Rider in Ableton Live, Logic Pro and FL Studio.

Known limits:
- macOS builds are not yet tested on real hardware.
- No AUv3 yet.
- Installers are not code-signed.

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
