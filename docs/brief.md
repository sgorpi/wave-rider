# Wave Rider — Brief

## What it is

Wave Rider is an audio effect (with MIDI input) that continuously fits a polynomial to the last few milliseconds of the incoming audio and then *plays the polynomial instead of the audio*. The fit is a sliding-window least-squares approximation with discrete Legendre polynomials (the algorithm from the Fast Function Approximation Library, FFAL).

The polynomial can be read at up to four positions at once:

- **Inside the window** (the recent past): the fit acts as a smoother. Short windows and high degrees follow the signal closely; long windows and low degrees round it off.
- **Beyond the newest sample** (the future): the fit becomes a predictor. It overshoots, exaggerates transients and adds bright, unstable artifacts. These artifacts are the point of the plugin, not a defect.

Each reading ("evaluation slot") can be placed back into the output at a different moment than it was taken, so a prediction of "3 ms from now" can be played now, 3 ms from now, or slightly in the past.

## Sonic character

- At rest (one slot, position 0): a gentle, slightly soft version of the input.
- Positions pushed into the future: aggressive presence, splatter, harsh predictive distortion that reacts to how fast the input is moving.
- Positions moving (LFO, envelopes, note tracking): flanger-, comb- and formant-like motion that is tied to the shape of the waveform rather than to a fixed delay.
- Inject offsets moving (LFO, envelopes): vibrato and Doppler-like pitch slides of a slot's output, like a modulated delay.
- Note mode: the read position is a number of cycles of the held MIDI note, so the effect resonates with the note being played.
- Residual mode: only what the polynomial could *not* follow — clicks, noise, transients, grit.
- Two wave-shapers, each with drive and a choice of grit (bias, foldback or bit crush), and an optional hard clip add conventional distortion on top.

## Controls in one sentence each

- **Pre-filter**: low-pass in front of the fit, to tame what the polynomial tries to follow.
- **Degree / Window**: how flexible the polynomial is and how much history it sees.
- **Peak cut**: cuts the resonance peak that every slot reading at or beyond the newest sample has at the same frequency, which gives the wet sound a band-pass colour.
- **4 evaluation slots**: where to read the polynomial, where to place the result, how loud, which polarity, and how much the LFOs and envelopes move the read and inject positions. LFO 2 and envelope 2 can also turn a slot's level down: tremolo, a morph between two slots, or a slot that opens or ducks with each note. Tame keeps a slot that reads far beyond the newest sample at about the level of the input.
- **2 LFOs, 2 envelopes, glide**: shared movement sources; the LFOs follow the song position while the host plays (with a phase offset each), so a passage always moves the same way; the envelopes (each with a curve) and note tracking follow MIDI (monophonic, last note).
- **Shapers, hard clip, mix, residual, gains**: tone and level.
- **Lookback**: opt-in latency (0 / 5 / 20 ms) that allows placing results in the past.

## User interface

Native JUCE editor, everything on one page. Global (presets, randomiser, the fit and the mix) and the modulation sources sit on top; below them the four slots are rows of one matrix, so each control lines up with the same control in the other slots, with Tone to their right. A scope strip shows the recent waveform, the fitted polynomial drawn over its window and extended to the read positions, and a marker per slot. The wave refreshes slowly (or freezes) so it can be read, while the markers move smoothly; the time axis follows the slots' reach, so it holds still under modulation. A second view shows the fit of a still step. It opens large over the modulation section.

## What "done" sounds and looks like

1. With default settings the plugin is close to transparent (below 0 dBFS, where the default hard clip does nothing), zero-latency, and passes pluginval.
2. Sweeping one slot's position from the past into the future goes smoothly from "soft" to "aggressive" without clicks.
3. Playing a MIDI note while audio runs audibly tunes the effect to that note; glide slides it.
4. No setting, however extreme, produces output above the safety ceiling, a NaN, or a stuck silent state.
5. Changing degree or window while playing does not click.
6. Sessions and presets reload exactly.

## Not in this version

Planned and deferred work is in [roadmap.md](roadmap.md).

## Licence

Wave Rider is released under GPL-3.0-or-later. `source/dsp/PolyFit.*` is derived from FFAL and stays under LGPL-3.0-only. FFAL itself is in `tests/reference/ffal/` (LGPL-3.0), used only by the tests. JUCE is used under the AGPLv3. See the README, "Licence".
