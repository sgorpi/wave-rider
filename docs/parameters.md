# Wave Rider — Parameters

This is the contract. IDs are camelCase and never change after the first release; only display names may. All parameters live in one `AudioProcessorValueTreeState` and are declared with `juce::ParameterID { "<id>", 1 }`.

## Conventions

- **Position** is an offset from the newest input sample. Negative = the past (inside the window while the offset is shorter than the window), 0 = the newest sample, positive = extrapolated future.
- **Inject offset** is where a slot's value lands in the output relative to the moment it was computed. Negative values need Lookback.
- "Sym. skew" means the range is skewed symmetrically around 0 so that small values near the centre get most of the knob travel. Zero sits where it would on a linear knob (the middle for a symmetric range, 2/7 of the way for `slotNInjectMs`), and each side follows a square law: half-way from zero to an end gives a quarter of that end's value.
- "Log skew" is a true logarithmic mapping: equal knob travel per octave.
- Smoothing "block" means the value is read once per block with no ramp; "none" means a switch.
- **Text** (what the editor and the host show): dB, %, envelope times, Glide and Phase with 2 decimals; Position, Inject, Cycles, Window and LFO Rate with 3; the pre-filter with 1. A slot Level at the bottom of its range shows `-inf`. Typed text is a number, optionally followed by the unit; a decimal comma counts as a point. On the Hz parameters a `k` multiplies by 1000 (`1.5k`, `1.5 kHz`). `-inf` and `inf` give the ends of the range; any value out of range is clamped.

## Global: input and fit

| ID | Name | Type | Range | Default | Unit | Smoothing |
|----|------|------|-------|---------|------|-----------|
| `inputGainDb` | Input | float | -24 .. +24 | 0 | dB | 20 ms |
| `preFilterHz` | Pre-filter | float | 20 .. 20000, log skew | 20000 | Hz | 20 ms glide in log frequency, with no corners; coefficients set every sample while it moves |
| `polyDegree` | Degree | int | 0 .. 8 | 3 | — | stepped; 10 ms crossfade between old and new degree |
| `polyWindowMs` | Window | float | 0.1 .. 50, log skew | 2.0 | ms | stepped to whole samples; new fit warms up, then 10 ms crossfade |
| `lookback` | Lookback | choice | 0 ms / 5 ms / 20 ms | 0 ms | — | none; not automatable, changes reported latency |

Notes:
- The window in samples is `round(polyWindowMs * sampleRate / 1000)`, clamped to at least `polyDegree + 2`.
- Degree 0 is a moving average.
- The pre-filter is a 12 dB/oct low-pass. Between 18 kHz and 20 kHz it is blended out along an S-curve, and at 20 kHz it is not in the signal path at all. Details in architecture.md, "Pre-filter".

## Global: modulation sources

| ID | Name | Type | Range | Default | Unit | Smoothing |
|----|------|------|-------|---------|------|-----------|
| `glideMs` | Glide | float | 0 .. 2000, skewed toward 0 | 20 | ms | is itself the smoothing time of the note period |
| `lfo1RateHz` | LFO 1 Rate | float | 0.01 .. 50, log skew | 1.0 | Hz | block |
| `lfo1Sync` | LFO 1 Sync | bool | — | off | — | none |
| `lfo1Division` | LFO 1 Division | choice | 4 bars .. 1/32, with dotted and triplet values, sorted by length (see notes) | 1/4 | — | none |
| `lfo1Shape` | LFO 1 Shape | choice | Sine / Triangle / Saw Up / Saw Down / Square / Sample & Hold | Sine | — | none |
| `lfo1Phase` | LFO 1 Phase | float | 0 .. 360 | 0 | ° | 20 ms, per sample |
| `lfo1Restart` | LFO 1 Restart | choice | Song / Every note / First note | Song | — | none; the reset goes through the 1 ms slew |
| `lfo2RateHz` | LFO 2 Rate | float | 0.01 .. 50, log skew | 0.25 | Hz | block |
| `lfo2Sync` | LFO 2 Sync | bool | — | off | — | none |
| `lfo2Division` | LFO 2 Division | choice | same list as LFO 1 | 1 bar | — | none |
| `lfo2Shape` | LFO 2 Shape | choice | same list as LFO 1 | Triangle | — | none |
| `lfo2Phase` | LFO 2 Phase | float | 0 .. 360 | 0 | ° | 20 ms, per sample |
| `lfo2Restart` | LFO 2 Restart | choice | same list as LFO 1 | Song | — | none; the reset goes through the 1 ms slew |
| `envAttackMs` | Env 1 Attack | float | 0.1 .. 5000, log skew | 5 | ms | block |
| `envDecayMs` | Env 1 Decay | float | 1 .. 5000, log skew | 200 | ms | block |
| `envSustain` | Env 1 Sustain | float | 0 .. 100 | 50 | % | block |
| `envReleaseMs` | Env 1 Release | float | 1 .. 10000, log skew | 300 | ms | block |
| `envCurve` | Env 1 Curve | float | -100 .. +100 | 0 | % | block; the running segment continues from its level |
| `env2AttackMs` | Env 2 Attack | float | 0.1 .. 5000, log skew | 1 | ms | block |
| `env2DecayMs` | Env 2 Decay | float | 1 .. 5000, log skew | 300 | ms | block |
| `env2Sustain` | Env 2 Sustain | float | 0 .. 100 | 0 | % | block |
| `env2ReleaseMs` | Env 2 Release | float | 1 .. 10000, log skew | 300 | ms | block |
| `env2Curve` | Env 2 Curve | float | -100 .. +100 | 0 | % | block; the running segment continues from its level |

Notes:
- MIDI is monophonic, last-note priority. Every note-on retriggers both envelopes; they release when the last held note is released. The envelopes react to MIDI notes only, not to the audio: without notes they stay at 0.
- Envelope 1 defaults to a swell (5 / 200 ms / 50 % / 300 ms), envelope 2 to a pluck (1 / 300 ms / 0 % / 300 ms).
- **Curve** shapes every segment of its envelope (attack, decay and release). 0 is linear, as in 0.1.0. Positive starts fast and ends slow ("logarithmic"); negative starts slow and ends fast ("exponential"). With `c` the curve as −1 .. +1 and `t` the time through the segment (0 .. 1), the segment covers the fraction `(1 − e^(−k t)) / (1 − e^(−k))` of its way, `k = 6 c`. At +100 % it covers 63 % in the first sixth of its time. A segment takes its full time at any curve. A retrigger, a release or a moved Curve or Sustain continues from the current level, so the envelope does not jump.
- The note period keeps its last value when no note is held (initial value: A3, 220 Hz).
- LFOs are bipolar (-1 .. +1); the envelopes are unipolar (0 .. 1).
- While the host transport plays, the LFO phase follows the song: synced, from the song position in quarter notes; unsynced, from the song time in seconds. The same passage therefore always gets the same LFO phase, whenever Sync was switched on. With the transport stopped (or no host transport) the LFOs run free and snap back to the song on play. Details in architecture.md, "Modulation sources".
- **Restart** sets what the LFO phase follows; Sync still sets only the rate.
  - **Song**: the transport, as described above.
  - **Every note**: every note-on restarts the cycle at Phase °, at the note's sample. In between, the LFO runs on at its rate or tempo and is not tied to the transport.
  - **First note**: like Every note, but only a note-on while no other note is held restarts the cycle, so legato playing runs on.
  - Until the first note arrives, an LFO in a note mode runs free. Sample & Hold draws a new value at every restart. More entries (e.g. a one-shot) may be appended later; existing entries keep their order.
- **Phase** shifts the LFO's cycle: 0° is the shape's own start (Sine at 0 rising, Triangle at 0 rising, Saw Up at −1, Saw Down at +1, Square at +1), 90° is a quarter cycle later. It acts the same with Sync on or off. Automating across the 360/0 wrap sweeps back through the whole cycle; that is accepted.
- A synced LFO takes one division per cycle. A bar is four quarter notes, whatever the host's time signature. Without a host tempo the LFO runs at its Hz rate.
- The division list has 16 entries, sorted from slow to fast. The order is the saved index:

  | Index | Division | Quarter notes | Index | Division | Quarter notes |
  |---|---|---|---|---|---|
  | 0 | 4 bars | 16 | 8 | 1/8 dotted | 0.75 |
  | 1 | 2 bars | 8 | 9 | 1/4 triplet | 2/3 |
  | 2 | 1 bar | 4 | 10 | 1/8 | 0.5 |
  | 3 | 1/2 dotted | 3 | 11 | 1/16 dotted | 0.375 |
  | 4 | 1/2 | 2 | 12 | 1/8 triplet | 1/3 |
  | 5 | 1/4 dotted | 1.5 | 13 | 1/16 | 0.25 |
  | 6 | 1/2 triplet | 4/3 | 14 | 1/16 triplet | 1/6 |
  | 7 | 1/4 | 1 | 15 | 1/32 | 0.125 |

  State version 1 (0.1.0) had another order. Sessions and presets from it are migrated (architecture.md, "State versions"). Host automation of a Division is not: it now selects other divisions.
- `glideMs` is skewed so that 200 ms sits at the middle of the knob.

## Per slot (N = 1 .. 4)

Replace `N` with the slot number, e.g. `slot1PosMs`.

| ID | Name | Type | Range | Default | Unit | Smoothing |
|----|------|------|-------|---------|------|-----------|
| `slotNOn` | Slot N On | bool | — | slot 1 on, others off | — | 10 ms gain fade |
| `slotNMode` | Slot N Mode | choice | Free / Note | Free | — | none; position glides over 20 ms |
| `slotNPosMs` | Slot N Position | float | -25 .. +25, sym. skew | 0 | ms | 20 ms, per sample |
| `slotNPosCycles` | Slot N Cycles | float | -2 .. +2 | -1 | cycles | 20 ms, per sample |
| `slotNInjectLink` | Slot N Link | bool | — | off | — | none; inject offset glides over 20 ms |
| `slotNInjectMs` | Slot N Inject | float | -20 .. +50, sym. skew | 0 | ms | 20 ms, per sample |
| `slotNGainDb` | Slot N Level | float | -60 .. +12 (-60 = silent) | 0 | dB | 20 ms |
| `slotNInvert` | Slot N Invert | bool | — | off | — | 10 ms gain fade through zero |
| `slotNCeilingDb` | Slot N Ceiling | float | -24 .. +24 | +24 | dB | 20 ms, per sample |
| `slotNCeilingShape` | Slot N Ceiling Shape | choice | Hard / Log | Hard | — | 10 ms crossfade |
| `slotNLfo1Depth` | Slot N LFO 1 | float | -100 .. +100, sym. skew | 0 | % | 20 ms |
| `slotNLfo2Depth` | Slot N LFO 2 | float | -100 .. +100, sym. skew | 0 | % | 20 ms |
| `slotNEnvDepth` | Slot N Env 1 | float | -100 .. +100, sym. skew | 0 | % | 20 ms |
| `slotNEnv2Depth` | Slot N Env 2 | float | -100 .. +100, sym. skew | 0 | % | 20 ms |
| `slotNInjectLfo1Depth` | Slot N Inject LFO 1 | float | -100 .. +100, sym. skew | 0 | % | 20 ms |
| `slotNInjectLfo2Depth` | Slot N Inject LFO 2 | float | -100 .. +100, sym. skew | 0 | % | 20 ms |
| `slotNInjectEnvDepth` | Slot N Inject Env 1 | float | -100 .. +100, sym. skew | 0 | % | 20 ms |
| `slotNInjectEnv2Depth` | Slot N Inject Env 2 | float | -100 .. +100, sym. skew | 0 | % | 20 ms |
| `slotNLevelLfo2Depth` | Slot N Level LFO 2 | float | -100 .. +100, linear | 0 | % | 20 ms |
| `slotNLevelEnv2Depth` | Slot N Level Env 2 | float | -100 .. +100, linear | 0 | % | 20 ms |
| `slotNTame` | Slot N Tame | bool | — | off | — | 10 ms fade |

Notes:
- In **Free** mode the position is `slotNPosMs`. In **Note** mode it is `slotNPosCycles` times the period of the tracked note; `slotNPosMs` is ignored. Both parameters keep their values when the mode changes.
- Modulation depth of 100 % equals the full range of the active mode: 25 ms in Free, 2 cycles in Note. Final position = base + sum of (source × depth), over LFO 1, LFO 2, envelope 1 and envelope 2.
- State version 1 (0.1.0) had twice these ranges, and 100 % depth was 50 ms or 4 cycles. Sessions and presets from it are migrated: depths are doubled, so the modulation stays the same (architecture.md, "State versions"). A depth above 50 % becomes 100 % and loses reach. A position outside the new range is clamped. Host automation is not migrated.
- With **Link** on, the base of the inject offset is the final (modulated) position and `slotNInjectMs` is ignored. A perfect prediction then lands exactly where the real sample would be.
- The **inject depths** move the inject offset the same way the position depths move the position: inject offset = base + sum of (source × depth), where the base is `slotNInjectMs`, or the final position with Link on. 100 % depth is 20 ms in both modes; Note mode does not change the unit. A moving inject offset works like a modulated delay, so an LFO here gives vibrato: the pitch swing is about 2π × rate × depth (at 5 Hz, 1 ms of depth ≈ ±54 cents).
- The inject offset is clamped to `-lookback .. +50 ms` after the modulation is added. With Lookback at 0 ms, negative inject values act as 0, so for an even vibrato at Lookback 0 set `slotNInjectMs` at least as large as the modulation depth, plus about 0.2 ms so the read stays clear of the linear zone near the newest sample (architecture.md, "Definitions"). With Lookback 20 ms, the offset can swing around 0 and stays aligned with the dry signal.
- **Level LFO 2** and **Level Env 2** modulate the slot's level. They only turn it down, so they add no clipping: Level stays the maximum. With `d` the depth as −1 .. +1:
  - LFO 2: `g_lfo = 1 − |d| · (1 − sign(d) · lfo2) / 2`. At +100 % the level follows LFO 2 from silence (at −1) to full (at +1), a full tremolo. A negative depth flips the phase, so two slots at +100 % and −100 % take turns at a constant total level (a morph).
  - Env 2, `d > 0`: `g_env = 1 − d · (1 − env2)`; the envelope opens the slot. **The slot is then silent (at +100 %) or quieter until a MIDI note arrives.**
  - Env 2, `d < 0`: `g_env = 1 − |d| · env2`; the envelope ducks the slot.
  - `g = g_lfo · g_env`, applied after the Ceiling together with Level and Invert, like a VCA: the ceiling's distortion does not change. At depth 0 the factor is exactly 1.
  - Steps in the source pass through: LFO 2's 1 ms slew limit softens Square and Sample & Hold, and an attack as short as 0.1 ms clicks if you set it so.
  - There are no level depths for LFO 1 or envelope 1.
- **Tame** turns the slot down as its position moves outside the window, on either side, where the fit gains level. The cut grows with the distance from the window in windows, starts softly at the edge, and is half of the fit's noise power gain in dB, so far positions still clip and distort. It only attenuates: positions inside the window, and degree 0, are not changed. It follows the base position (Position or Cycles), not the modulation, so LFO and envelope still swing the level. It follows the degree and the window, and acts before the Ceiling. Off, the slot is bit-identical to one without it. Details in architecture.md, "Tame".
- **Ceiling** shapes the slot's value before the safety clamp and before Level. With `T` = the ceiling as a gain and `x` the fit's value:
  - `T = 16 · 10^((dB − 24) / 20)`: 16 at +24 dB, 1.01 at 0 dB, 0.064 at −24 dB. The scale is 0.08 dB off a plain dB-to-gain conversion so that the top of the range lands exactly on the ±16 safety clamp, which is what makes the default bit-identical to a slot without a ceiling.
  - `T` glides in a straight line in dB over 20 ms. A Hard/Log change crossfades the two shapes over 10 ms.
  - **Hard**: `clamp (x, −T, T)`, which flat-tops at T. A low ceiling is the same as a pre-gain into a clip, with the makeup already done.
  - **Log**: `T · asinh (x / T)`, which is linear well below T and grows only logarithmically above, so extreme extrapolations keep their motion instead of flat-topping. A swing of 40 000 × full scale comes out at about 11 T.
  - Then the fixed ±16 safety clamp (architecture.md, "Safety") and Level. At the default (+24 dB, Hard) the ceiling is the safety clamp itself, so sessions and presets without these parameters sound exactly as a slot without a ceiling.
  - More shapes may be appended to the end of the choice list later; existing entries keep their order.
- Slot defaults give a near-transparent plugin: slot 1 reads the fit at the newest sample and plays it immediately.

## Global: tone and output

| ID | Name | Type | Range | Default | Unit | Smoothing |
|----|------|------|-------|---------|------|-----------|
| `peakCutDb` | Peak Cut | float | -12 .. 0 | 0 | dB | 20 ms; its frequency follows Degree and Window and glides with their crossfades |
| `evalDriveDb` | Eval Drive | float | 0 .. 36 | 0 | dB | 20 ms |
| `evalGritType` | Eval Grit Type | choice | Bias / Foldback / Bit Crush | Bias | — | 10 ms crossfade |
| `evalGrit` | Eval Grit | float | 0 .. 100 | 0 | % | 20 ms |
| `wetMode` | Wet Mode | choice | Normal / Residual | Normal | — | 10 ms crossfade |
| `mix` | Mix | float | 0 .. 100 | 100 | % | 20 ms |
| `totalDriveDb` | Total Drive | float | 0 .. 36 | 0 | dB | 20 ms |
| `totalGritType` | Total Grit Type | choice | Bias / Foldback / Bit Crush | Bias | — | 10 ms crossfade |
| `totalGrit` | Total Grit | float | 0 .. 100 | 0 | % | 20 ms |
| `hardClipOn` | Hard Clip | bool | — | on | — | 10 ms crossfade |
| `hardClipDb` | Clip Level | float | -24 .. 0 | 0 | dBFS | 20 ms |
| `outputGainDb` | Output | float | -24 .. +24 | 0 | dB | 20 ms |
| `bypass` | Bypass | bool | — | off | — | 10 ms crossfade to latency-aligned dry; returned from `getBypassParameter()` |

Notes:
- **Peak cut** is a bell cut on the sum of the four slots, before the Eval shaper. It sits at the peak that the fit puts into every slot at or beyond the newest sample, at `c(d) / W` (degree `d`, window `W`). The value is by how much that peak goes down: −6 dB lowers it by 6 dB, −12 dB by about 12 dB. At 0 dB it is not in the path. At degree 0 it does nothing. Details in architecture.md, "Peak cut".
- **Hard Clip** is on by default and in every factory preset, at 0 dBFS, so a slot far beyond the window cannot send more than full scale to the host. Below 0 dBFS it changes nothing. Sessions keep their own setting.
- **Eval shaper** acts on the sum of the four slots; **Total shaper** acts after the mix.
- **Drive** pushes the signal into a tanh curve with compensated output level.
- **Grit** adds a second kind of distortion in front of that tanh curve, after the drive gain. The amount is 0 .. 100 %; at 0 % every type is inactive. The type selects what the amount does:
  - **Bias**: adds a DC offset before the curve (0 .. 1.0 at full amount) and removes the resulting DC afterwards, giving asymmetric, even-harmonic distortion.
  - **Foldback**: reflects the signal back at a threshold, relative to the input before the drive. The number of folds depends on the amount only; drive saturates the folded signal.
  - **Bit Crush**: quantises the amplitude, from 16 bits down to about 2 bits at full amount. Amplitude only; no sample-rate reduction.
- **Drive** of `g` (as a gain) shapes with `tanh (s v) / s`, `s = (g − 1) / g`: a straight line at 0 dB, close to `tanh` at high drive. The output is scaled so a full-scale input stays at full scale; quiet signals are raised by up to the drive. At 0 dB drive and 0 % grit a shaper is exactly transparent. Formula and reasons in architecture.md, "Shapers".
- Grit acts on the driven signal (after the drive gain). Foldback's threshold is scaled by the drive, which is the same as folding before the drive. Mapping from amount `a` (0 .. 1), signed off by ear:
  - Bias offset `b = a`. Bias also bends the curve itself, from the drive's curve towards a full `tanh` by `sqrt (a)`, so it is heard without drive: on a −6 dBFS sine at 0 dB drive the second harmonic is about −52 dB at 10 %, −40 dB at 20 %, −25 dB at 50 % and −15 dB at 100 %.
  - Foldback fold ratio `r = (1 + (R − 1) a) × (1 − e^(−a / 0.01))`, threshold `T = 1 / r` relative to full scale, applied as `g T` on the driven signal. `R = 8`, set by ear. So `r` is 0 at 0 % (no folding), about 1 from 3 % (a full-scale peak just touches `T`), 4.5 at 50 %, and 8 at 100 %. The onset term brings `T` in from infinity, so the first steps of the knob do not fold a signal above full scale all at once. When `T` is below full scale the output is scaled back up to full scale.
  - Bit Crush depth `bits = 16 − 14 a`, step `2 / 2^bits` (16 bits at 0 %, 9 at 50 %, 2 at 100 %), on the driven signal.
- IDs, ranges, the meaning of each type and the mappings above are fixed.
- More grit types may be appended to the end of the choice list later. Existing entries keep their order, so saved sessions keep their type. Host automation of the type parameter is the exception: its normalised values shift when the list grows.
- **Residual** outputs the shaped wet signal minus the (latency-aligned) dry signal.
- **Mix** is a linear blend of dry and wet. Dry is taken after the input gain and before the pre-filter.

## Not parameters

- **Safety ceiling**: a fixed, non-defeatable clip at ±2.0 (+6 dBFS) after the output gain, plus replacement of NaN/inf by silence. No ID, not stored.
- **Scope view** (Live, Step or Off; default Live), **scope freeze / refresh rate** (how often the Live wave redraws: Very slow 0.5, Slow 1, Medium 5, Fast 30 per second; default Slow) and the **editor size**: editor-only state, stored as properties of an `Editor` child of the plugin state tree, not automatable.
- **Randomiser settings** (amount, ticked groups, ticked slots): stored as a `Randomiser` child of the plugin state tree, not automatable. See "Randomiser groups" below.
- **Current preset** (name, source, path, modified flag): stored as a `Preset` child of the plugin state tree, not automatable. A preset file holds every parameter above except `bypass`. See presets.md.
- **Whether the large scope is open**: not stored; the editor opens with it closed.
- **MIDI routing hint dismissed**: one flag per host, per user and machine, in a settings file in the user's application data folder. Not in the session. See architecture.md, "MIDI routing hint".

## Randomiser groups

The Randomise button changes the parameters in the ticked groups. Slot groups apply only to the ticked slots (Slot 1–4 tickboxes). The amount formula is in architecture.md, "Randomiser".

| Group | Parameters | Default | Notes |
|-------|------------|---------|-------|
| Position | `slotNPosMs`, `slotNPosCycles` | ticked | both, whatever the mode, so a later mode switch also lands somewhere new |
| Position modulation | `slotNLfo1Depth`, `slotNLfo2Depth`, `slotNEnvDepth`, `slotNEnv2Depth` | ticked | |
| Inject | `slotNInjectMs` | ticked | |
| Inject modulation | `slotNInjectLfo1Depth`, `slotNInjectLfo2Depth`, `slotNInjectEnvDepth`, `slotNInjectEnv2Depth` | ticked | |
| Slot level | `slotNGainDb`, `slotNCeilingDb`, `slotNCeilingShape` | off | random range of the level limited to −24 .. 0 dB, so four slots cannot all jump to +12 dB; of the ceiling to −12 .. +24 dB, so a slot does not land on a quiet square wave |
| Slot switches | `slotNMode`, `slotNInjectLink`, `slotNInvert`, `slotNTame` | off | |
| Level modulation | `slotNLevelLfo2Depth`, `slotNLevelEnv2Depth` | off | |
| Fit | `polyDegree`, `polyWindowMs`, `preFilterHz` | off | |
| LFO shape and rate | `lfoNRateHz`, `lfoNDivision`, `lfoNShape`, `lfoNPhase` (N = 1, 2) | off | |
| Envelope and glide | `envAttackMs`, `envDecayMs`, `envSustain`, `envReleaseMs`, `envCurve`, `env2AttackMs`, `env2DecayMs`, `env2Sustain`, `env2ReleaseMs`, `env2Curve`, `glideMs` | off | |
| Tone | `peakCutDb`, `evalDriveDb`, `evalGritType`, `evalGrit`, `totalDriveDb`, `totalGritType`, `totalGrit` | off | random range of both drives limited to 0 .. 18 dB |

Never randomised:
- `inputGainDb`, `outputGainDb`, `mix`, `hardClipOn`, `hardClipDb`, `bypass`: they set levels and safety, not the character of the sound.
- `wetMode`: Residual changes what the plugin is for, not how it sounds.
- `lookback`: it changes the reported latency.
- `slotNOn`: the slots you have switched on are the ones you are working with.
- `lfoNSync`, `lfoNRestart`: they tie the plugin to the host's tempo and transport.

The coverage test makes sure every parameter is either in exactly one group or in this list.

## Count

5 + 23 + 4 × 21 + 13 = 125 parameters.

## Reserved for later

Not implemented yet; listed so the names stay free. See roadmap.md.

- `slotNFit` — which fit a slot reads, if a second polynomial fit is added.
- `poly2Degree`, `poly2WindowMs` — settings of that second fit.
- `slotNFeedback` — feeding a slot back into the fit.
- `oversampling` — oversampling factor. Decided for when it is built: choice Off / 2× / 4×, default Off, not automatable (it changes the reported latency, like `lookback`). Design in architecture.md, "Oversampling (deferred)".
