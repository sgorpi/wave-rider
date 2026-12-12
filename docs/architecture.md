# Wave Rider — Architecture

Parameter IDs referenced here are defined in [parameters.md](parameters.md).

## Signal chain

```
In → Input Gain ─┬─────────────────────────────── dry ──→ Delay(L) ─────────┐
                 └→ Pre-filter LP → PolyFit ─→ 4 × [Evaluate → Tame          │
                                                → Ceiling                    │
                                                → Level/Invert × level mod   │
                                                → Inject delay, read at L + q]│
   sum of the 4 slots → Peak cut → Eval Shaper                               │
                      → Wet Mode (Normal | wet − dry) ←──────────────────────┤
                                                    → Mix with dry ←─────────┘
   → Total Shaper → Hard Clip (optional) → Output Gain → Safety Ceiling → Out
```

`L` is the Lookback in samples and is the latency reported to the host. The bypass path is the untouched input delayed by `L` as well, so a bypassed plugin stays aligned with the latency the host compensates for.

The pre-filter is a 12 dB/oct state-variable low-pass; see "Pre-filter" below. Peak cut acts on the sum of the slots, before the Eval Shaper, so it does not touch the dry signal, which has no peak to cut.

Mix is computed as `dry × (1 − mix) + wet × mix`, which is exact at both ends.

The level modulation (`slotNLevelLfo2Depth`, `slotNLevelEnv2Depth`) is a factor of 0 .. 1 multiplied in with Level and Invert, after the Ceiling: a VCA that does not change the ceiling's distortion. See "Modulation sources".

Channels: mono and stereo. Each channel has its own fit, dry delay and four inject delays; all parameters and modulation sources are shared, so both channels read at the same positions.

## Definitions

For window size `W` samples, at input sample `n` the fit `P_n(x)` covers `x = 0` (oldest sample in the window) to `x = W − 1` (newest sample).

- A slot with position `p` samples computes `v = P_n((W − 1) + p)`. `p` is fractional; no interpolation is needed because the polynomial is continuous.
- A slot with inject offset `q` samples places `gain × v` at time `n + q`. Each slot has an inject delay per channel (`InjectDelay`): `gain × v` is pushed into it at time `n`, and the wet output for time `n − L` reads it back at a delay of `L + q`, using the `q` of that moment. The wet signal is the sum of the four reads.
- `q` is fractional and time-varying, so the read interpolates. It uses a 16-tap Kaiser-windowed sinc (β = 7, cutoff at Nyquist, 512 tabulated phases, each normalised to a sum of 1). A moving `q` is then a modulated delay: it changes the pitch, not the level.
- The sinc kernel needs 8 samples on either side of the read point, and there is no future to read. So below a delay of 7 samples the read is a linear interpolation, and between 7 and 9 samples it blends from linear to the full kernel. For the full quality, keep `L + q` above about 0.2 ms: at Lookback 0, set Inject that far above the inject modulation depth.
- `q` is limited to `−L .. +50 ms` before the read. A whole-sample delay returns the pushed value bit-exact.
- With Link on, the base of `q` is the slot's position. Switching Link glides between the slot's own offset and its position over 20 ms. The inject modulation is added on top in both cases (see below).
- When `q` rises faster than one sample per sample (deep, fast modulation, or a square LFO's 1 ms ramp), the read runs backwards in time. When `q` falls fast, the pitch goes up, and content pushed above Nyquist folds back, because the kernel's cutoff does not follow the speed. Both are accepted as part of the sound.
- Why not a scatter-write (each value added into the ring at `n + q`, as an earlier version did)? With linear weights it aliased audibly as soon as `q` moved by more than about 0.08 samples per sample (5 Hz at 15 % inject depth): about −20 dB at 10 kHz. With the sinc kernel, a read-side delay measured 7–18 dB cleaner than a sinc scatter at deep settings. `tests/InjectModTests.cpp` checks the result on a 10 kHz sine.

A constant position is a linear FIR filter (Savitzky-Golay smoothing inside the window, a high-boosting predictor beyond it). Everything non-static in the sound comes from moving `p` and `q`.

### Tame

Outside the window the slot's filter gains a lot of level. The gain grows with the degree and with the distance from the window, in windows. At one window beyond the newest sample with degree 3, the peak is about 40 dB above DC. Tame (`slotNTame`) turns the slot down by part of that gain.

- The fit's value at `p` is `h · window`, a FIR with taps `h`. With the orthonormal basis polynomials `φ_k` of the window, `‖h‖² = N(p) = Σ_{k ≤ d} φ_k(W − 1 + p)²`. This is the noise power gain. `PolyFit::noisePower` computes it with the basis recurrence the fit already has: O(d) per call, no samples needed.
- Inside the window (`−(W − 1) ≤ p ≤ 0`) the gain is exactly 1. Outside, `x` is the distance to the nearest edge of the window, in windows: `p / W` beyond the newest sample, `(−(W − 1) − p) / W` before the oldest. `N` is symmetric around the window centre, so both sides use the same law.
- A soft knee: the law is read at `x' = sqrt (x² + x₀²) − x₀`, so the cut starts with zero slope at the edge and joins the law after about a window.
- The knee is `x₀ = 0.25` windows (`EvalSlot::tameKneeWindows`).
- The cut is a fraction `s = 0.5` of the law in dB (`EvalSlot::tameStrength`): `g = (N(0) / N(x' W))^(s / 2)`. At `s = 1` and no knee, white noise outside the window is as loud as at `p = 0`. That is too much for music: most of its energy is at low frequencies, where the fit predicts well and gains little. A weaker cut also leaves some of the clipping. A moving average (degree 0) has the same `N` everywhere, so `g = 1`.
- The cut follows the slot's **base position**: `slotNPosMs`, or `slotNPosCycles` × the glided note period, without the LFO and envelope modulation (and through the mode crossfade). The modulation therefore still swings the level, and a modulated slot can still reach its extremes; only the average level is tamed. This was chosen by ear over following the modulated position, a 150 ms smoothed position, and the farthest or nearest point the modulation can reach.
- `g` is computed once per slot per sample, for channel 0's fit after its input is pushed. It depends only on the window, the degree and the base position, which all channels share.
- During a degree crossfade (`DegreeFade`), `g` is computed for both degrees and mixed with the crossfade's amount. During a window crossfade, `FitPair::crossfaded` mixes `g` of the old and the new fit, as it mixes their values.
- Switching Tame fades `g` in and out over 10 ms: `1 + amount × (g − 1)`. Off, the gain is exactly 1 and the slot is bit-identical to one without it.
- `g` is smooth in the position. Its slope is at most about `63 / W` per sample of position (full law, degree 8, shortest window); the knee and `s < 1` make it gentler.
- Tame acts before the Ceiling, so the ceiling sees the tamed value.
- `s` and `x₀` were set by ear: half the law still leaves clipping and distortion at far positions, and the knee removes the drop right at the window edge.

### Peak cut

A slot at a fixed position is a FIR filter. Inside the window (`p < 0`) it is a low-pass with no peak. At and beyond the newest sample it is a band-pass-like boost, with its peak at `f = c(d) / W`. The frequency depends only on the degree and the window, not on the position, so all slots share it. The height depends only on the degree and `p / W`. Peak cut (`peakCutDb`, `source/dsp/PeakCut.{h,cpp}`) is a bell cut at that frequency on the sum of the slots.

| Degree | `c(d) = f W` | Q of the peak at `p = W` | peak above DC at `p` = 0 | ½W | 1W | 3W | Q of the bell |
|---|---|---|---|---|---|---|---|
| 1 | 0.655 | 0.92 | +2.8 dB | +8.5 | +11.9 | +19.2 | 0.33 |
| 2 | 1.065 | 1.40 | +5.0 | +18.7 | +26.1 | +41.0 | 0.59 |
| 3 | 1.442 | 1.79 | +6.4 | +29.3 | +40.6 | +63.1 | 0.74 |
| 4 | 1.805 | 2.13 | +7.4 | +40.1 | +55.3 | +85.4 | 0.78 |
| 5 | 2.159 | 2.46 | +7.9 | +51.0 | +70.1 | +107.9 | 0.83 |
| 6 | 2.509 | 2.72 | +8.0 | +62.0 | +85.1 | +130.4 | 0.86 |
| 7 | 2.854 | 3.02 | +7.8 | +73.1 | +100.0 | +152.9 | 0.88 |
| 8 | 3.197 | 3.28 | +7.3 | +84.2 | +115.0 | +175.5 | 0.90 |

`c(d)` is measured at `p = W` with a window of 480 samples; from `p = ½W` outwards it changes by less than 1 %, and with the window by less than 1 % above 20 samples. At `p = 0` the peak sits up to 13 % higher. `tests/PeakCutTests.cpp` measures `c(d)` on `PolyFit`'s own taps, so the table cannot drift from the fit.

- The bell is the symmetric (RBJ) peaking shape, `H(s) = (s² + s A / Q + 1) / (s² + s / (A Q) + 1)` with `A = 10^(cut / 40)`, built as a TPT state-variable filter: damping `k = 1 / (Q A)`, output `x + k (A² − 1) × bandpass`. It stays stable while its frequency moves. At 0 dB the output is the input, bit for bit; the filter runs anyway, so its state is valid when the cut fades in.
- Q is not the peak's own Q. The bell's Q is its bandwidth at half the cut in dB, and the peak is steeper than a second-order resonance. With the peak's Q, −12 dB lowered the peak by only 6–8 dB (and by 5 dB with the form `x + (g − 1) × bandpass`). The bell's Q is fitted per degree so that the cut is by how much the peak goes down: at −6 dB by 6.0 dB, at −12 dB by 11.6–12.0 dB, for every degree and every position from `½W` outwards. The exception is degree 1 at `½W`, where the peak is only 8.5 dB above DC: there the response becomes flat at −8.5 dB.
- The bells are wide (Q 0.33–0.90): they also take some level from the slots' neighbouring frequencies. With white noise, a slot at `p = W` drops by about 6 dB at −12 dB.
- A moving average (degree 0) has no peak, so the cut is 0 there. During a degree crossfade (`DegreeFade`) the cut is mixed with the crossfade's amount.
- The frequency follows the fit being read. During a window crossfade it glides in log frequency between the old and the new window (`FitPair::crossfaded`); during a degree crossfade, between the two degrees, and Q with it. It is updated every 32 samples; the cut (20 ms ramp in dB) every sample.
- The frequency is limited to 0.45 × the sample rate. With the window at least `degree + 2` samples it never gets there (at most 0.32), so this is only a guard.

### Pre-filter

- A 12 dB/oct state-variable low-pass (`juce::dsp::StateVariableTPTFilter`).
- So that it is truly out of the path at its default, its output is blended with its input over the top of the range: fully filtered up to 18 kHz, fully unfiltered at 20 kHz, along `6t⁵ − 15t⁴ + 10t³`. Without the blend, the filter's phase shift at 20 kHz alone would limit the Residual null to about 30 dB at 1 kHz.
- The cutoff glides to a new value through four one-pole stages in log frequency (`LogGlide`), within 1 % after 20 ms. The filter's coefficients are set on every sample while it moves.
- Why: beyond the window, a high-degree slot boosts high frequencies by tens of dB (see "Peak cut"). It turns any corner in the filter's movement into a click. Measured with `[.prefiltersweep]`: a quiet sine chord (110–220 Hz), the cutoff automated once per block, the loudest 32-sample frame above 5 kHz relative to the output's RMS. At degree 8, 1 ms beyond the newest sample (2 ms window), a fast sweep (20 kHz ↔ 200 Hz four times a second) or jumps between 300 Hz and 5 kHz gave −22 to −29 dB. The coefficients were then updated every 32 samples, with a linear 20 ms ramp and a linear blend. Now they give −73 to −77 dB, the same as with the cutoff fixed. Degree 3 is at about −107 dB. Each of the three changes had a share: the 32-sample steps, the corners where a ramp starts and stops (worst with large blocks), and the corners of the blend when a sweep crosses 18–20 kHz fast.
- The block size does not matter from 32 to 512 samples.
- What remains is the fit itself. At degree 8 a full window ahead (+115 dB at the peak), even small, smooth changes in the input become loud high frequencies. With 2048-sample blocks and four full sweeps per second, degree 8 at 1 ms still reads about −54 dB. Peak cut and Tame reduce it, and a lower degree avoids it.

## Modulation sources (`ModSources`)

One set for the whole plugin, advanced once per sample.

- **Note**: held notes sit in a stack of 16, last-note priority; a seventeenth note drops the oldest. Any MIDI channel. The tracked note is the top of the stack and keeps its value when the stack empties. It is stored as a period in seconds, so it survives a sample-rate change, and starts at 220 Hz. Pitch bend is ignored.
- **Glide**: a one-pole smoother on the period with time constant `glideMs`; at 0 ms the period jumps.
- **Envelopes**: two ADSRs with the same trigger. Every note-on restarts both attacks from the current level, so a retrigger does not jump. The release starts when the stack empties (or on All Notes Off, CC 123, and All Sound Off, CC 120) and always takes the full release time from wherever the level is. A moved Sustain control is followed at 20 ms per full scale. Only MIDI triggers them.
- **Envelope curves**: each of attack, decay and release runs a phase `t` from 0 to 1 at a constant rate (one over the segment's time) and outputs `from + (to − from) · s(t)`, with `s(t) = (1 − e^(−k t)) / (1 − e^(−k))` and `k = 6 × curve` (`Envelope::maxCurveExponent`). The attack runs from 0 to 1, the decay from 1 to the sustain, the release from the level at the note-off to 0. When the phase is not known (a retrigger, or a changed Curve or Sustain during a segment) it is found again by inverting `s` at the current level, `t = −ln (1 − y (1 − e^(−k))) / k`, so the output continues from where it is. At curve 0 the envelope runs the linear code of 0.1.0 unchanged, so it is bit-identical. The phase is a double, so even a 5 s segment at the flat end of a steep curve keeps its timing.
- **LFOs**: the rate, synced, is `bpm / (60 × quarter notes of the division)`, and a bar counts as four quarter notes whatever the host's time signature. Without a host tempo the Hz rate is used. The phase follows the host transport (see "LFO phase and the transport" below), and `lfoNPhase` is added on top. The output passes a slew limit of one full swing (2.0) per millisecond: Sine and Triangle are slower than that at every rate and pass unchanged, while the jumps of Square, the saws, Sample & Hold and a shape change become 1 ms ramps instead of clicks in the position. Sample & Hold draws a new value at each new cycle (see below).

A slot's position is

```
modulation = env1 × depthEnv1 + env2 × depthEnv2 + lfo1 × depth1 + lfo2 × depth2   (depths as −1 .. +1)
Free:  p = posMs + modulation × 25 ms
Note:  p = (posCycles + modulation × 2) × period
```

A slot's inject offset uses the same sources with its own four depths:

```
injectModulation = env1 × injDepthEnv1 + env2 × injDepthEnv2 + lfo1 × injDepth1 + lfo2 × injDepth2
base = slotNInjectMs, or p with Link on (glided over 20 ms)
q = base + injectModulation × 20 ms                                          (both modes)
```

`q` is left unclamped in the slot's frame; the processor limits it to `−L .. +50 ms`. With all four inject depths at 0, `q` is exactly the base. A depth at 0 adds exactly `+0.0`, so a new source with its depth at 0 leaves the sum bit-identical.

A slot's level modulation (`EvalSlot::levelModulation`), with the depths `dL` (LFO 2) and `dE` (env 2) as −1 .. +1:

```
g_lfo = 1 − |dL| · (1 − sign(dL) · lfo2) / 2
g_env = 1 − dE · (1 − env2)   for dE > 0     (opens)
        1 − |dE| · env2        for dE < 0     (ducks)
g     = g_lfo · g_env, in 0 .. 1; exactly 1 with both depths at 0
```

`g` goes into the slot's frame as `levelMod`, next to the gain (Level × on fade × polarity), and both multiply the ceiled value. It is kept apart from the gain so that a slot ducked to silence still counts as on, for the scope and for the preset load's formed check.

A mode change crossfades between the two results over 20 ms. The final position is not limited: at full depths it can be far outside the window, where the fit is extreme and the ±16 clamp on the slot value takes over (see Safety).

`prepareToPlay` releases all held notes, resets the envelope and restarts the LFOs, and keeps the tracked note.

### LFO phase and the transport

Each LFO keeps a running phase `φ` in cycles. It is not wrapped, so the cycle number `floor (φ)` is known. The shape is read at `frac (φ + offset)`, with `offset` the smoothed `lfoNPhase / 360`. With `lfoNRestart` at Song, the phase is tied to the song while the host plays, so a passage always gets the same LFO movement, however often it is played and whenever Sync was switched on.

At the start of each `processBlock` (before the MIDI split) the processor reads `isPlaying`, the song position in quarter notes (`ppq`), the time in samples and the tempo, and passes them to `ModSources` along with the settings:

- **Synced, playing, with tempo and `ppq`:** `φ = ppq / quarterNotesOfDivision` at the first sample of every block, then it advances at the tempo rate per sample. The host's `ppq` already includes tempo automation, so the lock holds at any tempo. The corrections at block boundaries are a rounding error of the host. A Division change makes `φ` jump, and the 1 ms slew limit turns that jump into a ramp.
- **Not synced (or synced without a host tempo), playing, with a time in samples:** `φ = (timeInSamples / sampleRate) × rateHz` only on a **resync event**, and between events `φ` advances by `rateHz / sampleRate` per sample. Re-locking every block would make a moved Rate knob scrub the phase: at 60 s into the song, sweeping 1 → 2 Hz over one second would briefly run the LFO at about 60 Hz. The resync events are:
  - the transport starting,
  - a jump: the time in samples is not the previous block's time plus its length (relocation, loop wrap, scrubbing); a difference of one sample is not a jump, for hosts that round,
  - Sync being switched on or off, or Restart being set to Song,
  - `prepareToPlay` while playing.
  As a result, playback started from the same point always gives the same phase. If Rate is automated, starting at a different point can give a different phase. That is accepted: exact reproduction from every start point is impossible without integrating the whole rate automation from 0.
- **Transport stopped, no play head, or no position from the host (Standalone):** `φ` runs free at the current rate from where it was, so the LFOs keep moving while sounds are dialled in without playing. On the next play start the phase snaps to the song, through the 1 ms slew.
- A negative `ppq` or song time (pre-roll) works the same way: `floor` and `frac` are taken towards −∞.
- **Sample & Hold** draws a new value from its running random generator whenever `floor (φ + offset)` changes, including when that happens through a resync or a block-start correction. That way a correction just forward across a cycle boundary neither skips a step nor adds an extra one. A correction just back across a boundary (by less than 1/100 of a cycle) would draw twice, once going back and once crossing forward again, so it keeps the current value instead; a larger step back is a relocation and draws. The values themselves are not tied to the song; only the timing of the steps is.
- **Note restart** (`lfoNRestart` at Every note or First note) replaces the song lock completely. `ModSources::noteOn` (called at the event's sample, through the existing MIDI split) sets `φ` to 0 for every LFO in Every note, and for every LFO in First note when the note stack was empty before this note. Between restarts `φ` only advances, at the Hz or tempo rate, whether or not the transport plays, so Rate changes never make it jump. The result is still reproducible, because the notes sit at the same places in the song. All Notes Off and All Sound Off empty the stack, so the next note counts as a first note. A restart forces a new Sample & Hold value, even if `floor (φ + offset)` happens not to change. The value jump goes through the 1 ms slew, like a square edge.
- Switching `lfoNRestart` back to Song is a resync event.
- The latency from Lookback is ignored for the phase: the host's position refers to the input block, where the slots read the fit.

## The fit engine (`PolyFit`)

FFAL's `OrthogonalPolynomialSlidingWindow` cannot be used on the audio thread as it is: `evalPoly` and `getOrthogonalCoefficients` allocate a `std::vector` on every call, degree and window are fixed at construction, it throws string literals, and it prints to `std::cout`.

`PolyFit` is a new class in `source/dsp/` that implements the same recurrences with these differences:

- All storage is allocated once, sized for the maximum degree (8) and the maximum window (50 ms at the prepared sample rate).
- `configure(windowSamples)` recomputes `delta`, `qnorm` and the update coefficients without allocating, and clears the state. It is cheap (O(degree²)).
- `update(y)` is the FFAL update, always run at degree 8.
- `evaluate(x, degree)` takes the degree as an argument. Because the basis is orthogonal, the coefficients of a lower-degree fit are simply the first coefficients of the degree-8 fit. Changing `polyDegree` therefore needs no new fit: evaluate at the old and the new degree and crossfade for 10 ms. `DegreeFade` runs this crossfade once for all channels. Each sample it gives a `DegreeMix` (from, to, mix), which the slots, Tame and Peak cut read. A change that arrives during a crossfade waits for it to end.
- A window of `W` samples carries at most degree `W − 1`. `evaluate` limits the degree to that, so windows shorter than 9 samples work and need no special handling by the caller.
- Arithmetic is `double`.

FFAL 1.1 stays in `tests/reference/ffal/` unmodified and serves as the reference in tests. It is not compiled into the plugin.

### Changing the window, and numerical drift

Each channel owns a `FitPair`, which holds two `RefreshingFit` objects (active and shadow), each of which holds two `PolyFit` instances. That is four `PolyFit` per channel.

- **Drift refresh** (`RefreshingFit`): the recursive update accumulates rounding error with every window length it runs (FFAL has `restart()` for this, which is too expensive to call in one block). The two `PolyFit` instances of one window size run side by side, half a lifetime apart: each is cleared every 2 W samples and is read only while its age is between W and 2 W samples. The hand-over happens every W samples and is not crossfaded. Measured: over 10 minutes of full-scale noise the degree-8 fit stays within 2.4e-9 of a freshly built fit (windows of 10 and 96 samples at 48 kHz), where a single fit without refresh is off by more than 1e+10 after one second.
- **Window change** (`FitPair`): the shadow is configured for the new size and fed the live input alongside the active one. After `W_new` samples it holds a full window; the slots are then evaluated on both and crossfaded for 10 ms, after which the roles swap. If `polyWindowMs` changes again during a transition, the newest value is picked up when the transition ends.

The refresh lives inside each side of the pair, and not in the pair itself, because a transition can last thousands of window lengths of the smaller window (a 0.2 ms fit waiting for a 50 ms fit to fill). Both sides have to stay accurate for all of that time.

Cost per sample and channel: about 45 multiply-adds per `PolyFit` update at degree 8, always twice (both halves of the refreshing fit) and four times during a window change, plus one evaluation of at most 8 steps per slot (two during a degree crossfade, doubled again during a window crossfade).

### Numerical accuracy of the recursive update

Measured with the hidden survey test (`./build/Tests "[survey]"`): full-scale white noise, `PolyFit` compared with a direct least-squares solve of the same window.

- A fit that has just filled its window is accurate at every degree and every window length tested, including degree 8 with 50 ms at 192 kHz (9600 samples): the largest in-window error is below 1e-11.
- The error then grows with the number of updates since `configure()`, counted in window lengths, and faster for higher degrees. Window length and sample rate make no difference beyond that. It is a property of the recurrence (FFAL behaves identically), not of the port.

Largest in-window error, relative to a full-scale input (worst of the five window/rate combinations tested):

| Windows since configure | Degree 2 | Degree 3 | Degree 4 | Degree 6 | Degree 8 |
|---|---|---|---|---|---|
| 1 | 8e-16 | 2e-15 | 1e-14 | 3e-13 | 9e-12 |
| 2 | 4e-15 | 3e-14 | 2e-13 | 2e-11 | 1e-9 |
| 4 | 2e-14 | 3e-13 | 5e-12 | 1e-9 | 3e-7 |
| 8 | 6e-14 | 2e-12 | 8e-11 | 1e-7 | 1e-4 |
| 16 | 4e-13 | 1e-11 | 1e-9 | 6e-6 | 3e-2 |
| 32 | 6e-12 | 6e-10 | 5e-8 | 4e-4 | 6 |
| 256 | 8e-10 | 1e-6 | 1e-3 | 1e+3 | 1e+9 |
| 1024 | 3e-8 | 1e-4 | 5e-1 | 8e+6 | 1e+14 |

Half a window beyond the newest sample the degree-8 error is another 10 to 100 times larger.

What follows from this:

- No degree limit for long windows is needed.
- A refresh every 10 seconds is far too slow. With the default 2 ms window, 10 seconds is 5000 windows; even the default degree 3 would be off by more than 1e-3 by then, and degree 8 is unusable after about 16 windows.
- Decided: a freshly filled fit takes over every window length, so a fit is in use from 1 to 2 windows after it was cleared. That keeps degree 8 at about 1e-9 inside the window, and both fits simply run all the time. A hand-over every 2 windows (in use from 1 to 3 windows) would have saved a quarter of the updates at the price of a 300 times larger error and an idle/warming state to manage.

## Per-sample vs per-block

Per sample:
- Input gain, pre-filter (and its coefficients, while the cutoff moves), `PolyFit::update`.
- LFO phase, both envelopes, glide of the note period.
- Smoothed slot positions, inject offsets, gains and level modulation; Tame; evaluation and injection.
- Peak cut: the cut every sample, its frequency and Q every 32 samples.
- Shapers, mix, hard clip, output gain, safety ceiling.
- Crossfades (degree, window, wet mode, hard clip, bypass).

Per block:
- Read all parameter atoms once.
- MIDI: events are applied at their sample offset by splitting the block at each event. The raw bytes are read in place; no `juce::MidiMessage` is built.
- Host transport for the LFOs (playing, `ppq`, time in samples, tempo) and the LFO phase lock or resync; LFO rates, envelope times and the glide coefficient.
- Window size target (start a transition if it changed).
- Scope: the viewer count (`ScopeCapture::beginBlock`; see "Scope data").

Outside the audio thread:
- `lookback` changes call `setLatencySamples` from the message thread: directly when the parameter listener is called there, otherwise through an `AsyncUpdater`. It is also called in `prepareToPlay`, because `L` in samples depends on the sample rate.
- The audio thread reads the new `L` at a block boundary and then: fades the whole output (bypass path included) to silence over 10 ms, moves the read points of the inject delays and the dry delays, and fades back in over 10 ms. The delays keep their whole history, so the new read points have content straight away.

## State and memory (allocated in `prepareToPlay`)

Per channel:
- 4 × `PolyFit` (see "Changing the window, and numerical drift"), each with a history ring of `maxWindowSamples` doubles.
- Two delay lines of `maxLookbackSamples` (20 ms): the dry signal after the input gain, and the untouched input for bypass. Both are `SampleDelay`, a plain whole-sample ring; `juce::dsp::DelayLine` was not needed.
- 4 × `InjectDelay`, one per slot: `maxLookbackSamples + maxInjectSamples (50 ms) + 10` floats, rounded up to a power of two (8192 at 48 kHz, 16384 at 192 kHz).
- Pre-filter state; Peak cut state (two doubles).

Shared:
- `juce::SmoothedValue` per continuous parameter (21 per slot, about 12 global).
- 2 LFO phases (unwrapped) with their phase-offset smoothers and the last transport time for jump detection, 2 ADSRs, held-note stack (16 entries, fixed array), smoothed note period, a note-on counter.
- `ScopeCapture`: the input ring, the FIFO of four moments and the exchange's three snapshots. All are fixed-size members, not allocated; `prepare` only sets the lengths for the sample rate and clears the ring.
- The inject kernel table, 513 × 16 floats, built in the processor's constructor.

`reset()` clears all delays and fit state. `getTailLengthSeconds()` returns 0.05 + window length.

## Safety

1. Each slot value is clamped to ±16 before it enters its inject delay, so one extreme extrapolation cannot poison the delay with huge or infinite numbers. The slot's Ceiling (Hard or Log, parameters.md) acts first; the clamp stays as the last guard and is the ceiling itself at its default.
2. Non-finite input samples are replaced by 0 after the input gain, before the pre-filter, the fit and the dry path, so they cannot get into the window sums or the shapers' DC blocker. As a second line of defence, a non-finite slot value resets that channel's fit and the wet signal fades back in over 10 ms.
3. Fixed clip at ±2.0 after the output gain, always on; a non-finite output sample becomes 0. The clip sits before the bypass crossfade, so a bypassed plugin passes its input untouched.
4. `juce::ScopedNoDenormals` in `processBlock`.

## Shapers

Both shapers are instances of one `Shaper` class (`source/dsp/Shaper.{h,cpp}`): drive gain → grit stage → tanh → level compensation.

The grit stage is a table of plain functions with the signature `float (float x, float amount)` (`grit::functions`), indexed by the grit type choice. Each returns its input unchanged at amount 0. Adding a shape later means adding one function and appending one entry to the choice list.

`juce::dsp::WaveShaper` is not used for this stage. It applies a fixed one-argument function to each sample and has no way to pass a per-sample smoothed amount, which every grit type needs. The function table gives the same extensibility. `WaveShaper` remains an option for any future shape that has no amount control.

For a drive gain `g` (0 .. 36 dB) and a grit function `f`:

```
s = (g − 1) / g                          (0 at 0 dB, → 1 at high drive)
D(v) = tanh (s v) / s,  or v when s = 0
y = (D (f (g x)) − D (f (0))) / D (peak)
peak = g, or the foldback threshold g T when that is lower
```

- At 0 dB drive the curve is a straight line, so a shaper at 0 dB and 0 % grit is exactly transparent (bit-exact), so the default shapers change nothing. At high drive the curve approaches `tanh`.
- Dividing by `D (peak)` keeps a full-scale input at full scale at every drive, and keeps a folded full-scale signal at full scale at every foldback amount. Quiet signals are raised by `(g − 1) / tanh (g − 1)`, which approaches the drive itself (36 dB at full drive).
- Subtracting `D (f (0))` removes the static offset of Bias at once, so moving the Bias amount does not push a DC step through the DC blocker.
- Grit acts on the driven signal, in the units of the curve's input: more drive means a relatively finer grid with Bit Crush. Foldback is the exception: its threshold is `g T`, so `f (g x) = g × fold (x, T)` and the number of folds depends on the amount only. Drive then pushes the folded signal into the curve.
- Drive (as a linear gain) and amount are smoothed over 20 ms; both shapers are computed per sample, once for each channel, on the controls shared by all channels.

Details per type:
- **Bias** brings a curve of its own, so that it is heard at low drive: the biased signal goes through `D_b` with softness `s_b = s + (1 − s) × sqrt (a)`, normalised by `D_b (g)` (without this, an offset added and taken away again changes nothing at 0 dB drive, and Bias was barely audible below about 6 dB). The DC blocker (one-pole, 10 Hz) acts only on the difference to the plain curve, `(D_b (g x + b) − D_b (b)) / D_b (g) − D (g x) / D (g)`. That removes the DC the asymmetric curve makes from the signal, leaves the plain curve (and the input's own DC) alone, and is exactly 0 at 0 % grit, so no 10 Hz high-pass sits in the default path.
- **Foldback**: `T = 1 / r (a)` with the fold ratio `r` from parameters.md. `g T` is computed once per sample in `Shaper::advance()`, so `fold` gets a ready threshold. It is computed in closed form (triangle-wave reflection of period 4 T), not with a loop, so very large inputs cost the same as small ones. Inside the threshold the input is returned untouched, which also keeps a huge threshold at small amounts from swallowing the input in the arithmetic.
- **Bit Crush** rounds to the nearest multiple of a step size (mid-tread, so silence stays silent). The step size is continuous in the amount, so the amount sweeps without jumps in bit depth.
- Changing the type runs the old and new type in parallel for 10 ms and crossfades; a change during a crossfade waits for it to end. The DC blocker is cleared while neither side is Bias.

None of the grit types is band-limited; aliasing is part of the sound (oversampling is deferred, see "Oversampling (deferred)").

The **hard clip** follows the total shaper: `out + c × (clamp (out, ±level) − out)`, with `c` the 10 ms on/off fade and `level` the smoothed `hardClipDb` as a gain. It then passes the output gain, so with Output above 0 dB the clipped signal can be louder than `hardClipDb`.

Cost: measured with `benchmarks/Benchmarks.cpp`, four slots with inject modulation at degree 8, both shapers on Bias (the costliest type: three `tanh` per sample and channel) and the hard clip take about 0.32 ms per 512-sample stereo block at 48 kHz, 3 % of real time (0.2 ms without the shapers).

## Oversampling (deferred)

Not built yet (see roadmap.md): so far no aliasing has been heard that bothers. The design below is decided, so it does not have to be worked out again.

**Where aliasing comes from.** The fit and the slot evaluation create none: at a constant position a slot is a linear FIR filter of the input, and a moving position or inject offset only adds sidebands at modulation rates (except for content folded back by a fast-falling inject offset, see "Definitions"). The sources are the nonlinear stages: both shapers (tanh drive, Bias, and above all Foldback and Bit Crush), the hard clip, and, when they are hit, the ±16 slot clamp and the ±2 safety ceiling.

**Why the polynomial is not evaluated at the higher rate.** Evaluating `P_n` at sub-sample positions adds no information, because the fit only knows the base-rate input. It works like a crude polynomial interpolator. `P_n` read one sample ahead does not equal `P_{n+1}` at the same moment, so the sub-sampled signal steps at every base sample. That puts images at multiples of the base rate, and the shaper then mixes them back down. A proper half-band upsampler is cleaner, and cheaper than four slots × M evaluations.

**Design:**
- Upsample the summed slots (after Peak cut) and the dry signal. Run eval shaper → wet mode → mix → total shaper → hard clip at M×, then downsample. The fit, the slots, the inject delays, the output gain and the safety ceiling stay at the base rate.
- Linear-phase FIR half-band filters (`juce::dsp::Oversampling`), so dry and wet stay phase-aligned and the Residual null holds. The filter latency, which `getLatencyInSamples()` reports as fractional, is added to the reported latency on top of Lookback. A dry path that bypasses the oversampled section gets a matching fractional delay.
- `oversampling`: Off / 2× / 4×, default Off, not automatable. Off keeps the default plugin zero-latency and bit-transparent (done-criterion 1 in brief.md). All grit types are oversampled alike.
- Expected cost: the shapers are about 0.12 ms of the 0.32 ms per 512-sample stereo block, so 4× comes to roughly 5–8 % of real time in total.

Before building it, measure the alias levels of each shaper on a high sine at 44.1/48 kHz, so the gain can be judged.

## Editor

The editor is native JUCE (`source/ui/`). `MainPanel` lays everything out once at a fixed design size, 1200 × 610. The editor scales it as a whole with a transform, from 75 % to 200 %, and keeps the aspect ratio. The width is saved in the `Editor` child; a size saved with another aspect ratio keeps its width and takes the current ratio.

```
┌ header: logo, name, version ─────────────── Lookback, Wet mode, Bypass ┐
├ GLOBAL ───────────────────────────┬ MODULATION (or the large scope) ───┤
│ presets      Randomise, ▾, Undo   │ NOTE      LFO 1        LFO 2       │
│ Input … Peak Cut, Mix, Output     │ ENV 1              ENV 2           │
│ scope strip   [Live ▾] [expand]   │                                    │
├ READ ── link ── INJECT ── OUTPUT ── CEILING ──────────┬ TONE ──────────┤
│ SLOT 1                                                │ eval shaper    │
│ SLOT 2   one row per slot, the same columns           │ total shaper   │
│ SLOT 3                                                │ hard clip      │
│ SLOT 4                                                │                │
└───────────────────────────────────────────────────────┴────────────────┘
```

- **Two knob sizes** (`ui::knobSize`). Main knobs (cell 64 × 70, dial 42) everywhere, except the modulation depths, which are smaller (cell 50 × 70, dial 34). A depth knob keeps its name and value on the same lines as a main knob, so a row of mixed knobs reads straight across.
- **Knob input** (`KnobSlider`, for every knob and the randomiser's Amount): JUCE's own drag handling is replaced. A drag moves by the mouse's movement since the last drag event (right and up is more), so a modifier pressed or released mid-drag does not jump: 250 px for the full range, 2500 px with Cmd/Ctrl or Shift. It keeps the position along the range unsnapped, so small moves add up on Degree. One drag is one host gesture, which starts at the first move. A press released without a move opens a `ValueEntry` when it was on the value line, or on the dial with Cmd/Ctrl or Shift; the value line itself is display-only. Double-click returns to the default.
- **Mouse wheel** (`WheelSteps`): the wheel steps a knob by a clean step in its own unit, not by a fraction of the travel. Each parameter has a kind, by its ID: dB 0.5 dB, Position 0.05 ms, Inject 0.1 ms, Cycles 0.01, % 0.5 %, log knobs (Hz, Window, envelope times) one semitone (×2^(1/12)), Glide 1 ms below 17 ms and a semitone above (the two meet there without a jump), Phase 22.5°, Degree 1. Linear steps snap to their grid (−3.17 dB → −3.0 dB); ratio steps do not. Phase wraps; the rest stop at the ends. Cmd/Ctrl or Shift gives a tenth of the step (Phase 2.25°), except on Degree and the boxes. A slider with an interval (the randomiser's whole-percent Amount) moves at least one interval. The choice boxes (`WheelBox`: every choice parameter but Lookback, which changes latency, and the scope's view and rate) move one item per notch, up for the item above, and stop at the ends. Toggles ignore the wheel. A `WheelRun` adds the wheel's deltas into whole notches (deltaY, or deltaX when larger: macOS turns Shift+wheel sideways), skips inertial events, and keeps one host gesture open until 300 ms without an event, so a scroll is one undo step. One notch is JUCE's delta for one wheel click: 50/256 on Linux, 60/256 on Windows, 10/256 per line on macOS; a trackpad's smooth delta counts 50/256 per step.
- **Value entry** (`ValueEntry`): a text field over the value line, a child of the nearest component marked as a popup layer: `MainPanel`, or the randomiser options inside their modal call-out, where an entry outside would be blocked. Return or a click anywhere outside (a global mouse listener) applies, as one gesture; Escape cancels. A focus loss does not close it, because a Linux host moves the focus around for a while after a click (`FocusRequest`, shared with the overlays).
- **Slot matrix** (`SlotRow`, `SlotMatrix`): one row per slot, with the columns in `SlotRow::Columns`, so the same control sits at the same x in every slot. The chain between READ and INJECT is the slot's Link; while it is lit, Inject is disabled.
- **Scope**: one `ScopeFeed` fetches the snapshots (see "Scope data") and keeps what the views draw: the held wave, the time axis and the Step fit. The strip under the global knobs and the large view both draw from it: the exchange has a single reader, and both views always agree. The mode menu (Live, Step, Off) sits at the strip's top left and sets the mode of both; it is saved in the `Editor` child as `scopeMode`. The expand button sits at the top right. The large view opens over the Modulation section, which hides while it is open; Global and the slots stay usable. Off disables the expand button and closes the large view. Rate and Freeze are in the large view and act on the feed, so on the strip as well. Whether the large view is open is not saved. See "Scope views".
- **Randomiser options**: Randomise, ▾ and Undo sit in Global. ▾, or a right click on Randomise, opens the amount and the tick boxes in a `juce::CallOutBox` that is a child of the panel, not a native window, so it scales with the editor. It stays open while boxes are ticked; a click outside closes it. The options component lives as long as the editor, so its settings are always in view of the tests.
- **Overlays** (preset dialogs, the MIDI routing hint) cover the whole panel and scale with it, so a card that fits at 100 % fits at every size.

## Scope data (audio → editor)

`ScopeCapture` (`source/dsp/ScopeCapture.h`) is the audio side of the scope. The processor pushes the fit's input on channel 0 (after the pre-filter blend) into its ring of 150 ms, every sample, also with no scope open, so a scope that opens has history at once. The editor registers a viewer (`addViewer` / `removeViewer`); the count is read once per block. While at least one scope is open, the processor calls `advance` once per sample after the channels, and the module takes a `ScopeMoment` at most 30 times per second, at a sample. It only says when: on a capture sample it calls back, and the processor (`fillScopeMoment`) fills in:

- the 9 normalised coefficients of the fit being read, `W`, the target degree and the Lookback,
- per slot: whether it is audible, its position, its inject offset (limited to `−L .. +50 ms` as the audio path limits it), and its **reach** (below).

50 ms later the module publishes a `ScopeSnapshot` (`source/dsp/ScopeSnapshot.h`): the moment plus the ring in order, so the snapshot holds 100 ms of input up to the fit's newest sample and the 50 ms of input after it. The captures wait in a fixed FIFO of four (at 30 per second and 50 ms, at most two wait at a time). With no scope open nothing is taken or copied, and a scope that opens starts with an empty FIFO.

The snapshot is a fixed-size struct (150 ms at 192 kHz; at higher rates the scope shows less time), so filling it never allocates. It is handed over with a triple buffer (`LatestValueExchange`): the audio thread never waits, and the editor always gets the newest snapshot; snapshots it never fetched are overwritten. The picture is 50 ms behind the audio, which does not show at these redraw rates.

A slot's **reach** (`EvalSlot::getReach`) is how far its modulation can move its read and inject positions, from the settings, not from the sources' current values: `base ± (|LFO 1 depth| + |LFO 2 depth|) × unit`, plus each envelope's depth × `0 .. 1` on its side. The unit is 25 ms (Free) or 2 cycles × the glided note's period (Note); for the inject offset it is 20 ms, and with Link its base is the position's reach. During a mode or Link glide the ends are blended. It is computed from the smoothed depths at capture time only.

## Scope views

`ScopeFeed` fetches 30 times per second, in Live and Step, so the slot markers (a dot where a slot reads, a diamond where its value lands) move smoothly. Freeze stops fetching; everything stands still.

**Off.** The feed removes its viewer from `ScopeCapture` and stops its timer, so the audio thread takes and copies no moments, the editor redraws nothing and the Step fit is not computed. The views draw their background and a dim "Scope off". Back in Live or Step, the feed adds its viewer again and the capture starts afresh, as when a scope opens. The last picture stays until the first new snapshot.

**Time axis** (Live and Step). The view runs the same time either side of the fit's newest sample. It covers the window, the Lookback, and every active slot's reach and current positions (plus 5 %, so a marker at the end of its reach is not cut in half), up to the 50 ms of input the snapshot holds. The half-span is rounded up to a 1-2-5 step in ms. It grows at once, and shrinks only after the needed span has stayed below half of it for 2 s without a break (`HeldScale`). Because it follows the reach, an LFO or envelope does not move it; a new note or a small knob turn rarely does.

**Live.** The input around the fit, the polynomial over its window (solid) and extended to each active slot's read position (thin), and the markers. To the right of the fit's newest sample, in a lighter tint, is the input that came after it. A slot's value placed at inject offset `q` is mixed with the dry sample of input time `n + q` (with any Lookback, both are delayed by the same `L`), so the inject marker sits over the input sample its value lands on. The input and the fit are copied from the newest snapshot only at the rate menu's speed (Very slow 0.5, Slow 1, Medium 5, Fast 30 per second; default Slow), so the wave can be read. The markers come from the newest snapshot and sit on the held fit. The vertical scale follows the input's peak: up at once, down with a time constant of 0.25 s.

**Step.** A still unit step two thirds into the fit window, counted from its oldest sample (`ScopeFeed::stepAt`): 0 before it, 1 after it, ½ on a sample that falls exactly on the jump. The view draws the step, its fit over the window (solid) and out to the slots' reach (thin), and the slot markers moving live along it. It shows the smoothing and the overshoot without the noise of live audio. The step is off the centre on purpose: a step at the centre is point-symmetric around it, as are the odd-degree basis polynomials, while the even-degree ones are symmetric. The even degrees would then add nothing, and degree 2 would draw the same curve as 1, 4 the same as 3. At two thirds every degree changes the curve, by similar amounts. The step is fitted with a `PolyFit` of its own whenever the window changes. The vertical scale covers the step and the fit over the window and the reach, but at most 1.5 step heights beyond 0 and 1; a marker further out points off the scale. Like the time axis, it does not move with the modulation.

## Note light (audio → editor)

`ModSources` counts every note-on. At the end of each block the processor copies the count into an atomic (`getNoteOnCount`). The editor's note light polls it 30 times per second and stays lit for 100 ms after it changes, so even a short note shows. Both envelopes share the trigger, so one light covers them.

## MIDI routing hint

Live, Logic and FL Studio make it hard to send notes to an audio effect. The first time the editor opens in one of them, it shows an overlay with that host's routing steps (`source/ui/RoutingHint.{h,cpp}`). The host comes from `juce::PluginHostType`. "Got it" (or Escape) stores a flag for that host in `Wave Rider.settings`, a `juce::PropertiesFile` in the user's application data folder: `~/.config/Wave Rider` on Linux, `~/Library/Application Support/Wave Rider` on macOS (inside its container for the AUv3, so a sandboxed AUv3 asks once on its own), `%APPDATA%\Wave Rider` on Windows. The flag is per machine and user, not in the session. Other hosts never open the file.

The host and the flags are behind `routingHint::Services`; the tests fake both.

## Plugin state

`getStateInformation` writes the APVTS tree as XML with a `stateVersion` attribute (see "State versions" below). Editor-only properties and the `Randomiser` settings are children of the same tree. The `Editor` child holds `width`, `height`, `scopeFreeze`, `scopeRateHz` (0.5, 1, 5 or 30; stored in Hz rather than as an index, so adding a rate does not shift saved settings; an unknown value gives the default) and `scopeMode` (`Live`, `Step` or `Off`, by name; an unknown name gives Live); `source/ui/EditorState.h` has the keys. These keys are saved in sessions, so treat them like parameter IDs.

The tree also has a `Preset` child (`name`, `source`, `path`, `modified`), with its keys in `source/presets/PresetState.h`. presets.md, "What the session remembers", says what each key means.

The editor listens to the state tree, so a state the host loads while the editor is open updates the scope and random settings as well (the parameter controls follow through their attachments).

### State versions

Sessions and presets store their `stateVersion`. When a version changes what a stored value means, the old values are migrated on load.

- `source/StateMigration.{h,cpp}` holds the current version and one function that brings a map of values (ID → real value) up to it. A session (`setStateInformation`, on the `PARAM` children) and a preset (`presets::parse`) use the same function, so both give the same sound.
- A state or preset without `stateVersion` counts as version 1.
- Only the IDs present are migrated. Missing IDs still get their default. The values are clamped to the current ranges after the migration.
- A version above the current one is loaded as it is, as best effort.
- Host automation stores normalised values and is not migrated.
- Raise the version only when a stored value changes meaning (a reordered choice, a new range or unit). Adding a parameter needs no new version. Changes between two releases share one version.

| Version | Released in | Change |
|---|---|---|
| 1 | 0.1.0 | First version. |
| 2 | 0.2.0 | LFO divisions sorted by length. `lfo1Division` and `lfo2Division`, old → new index: 0→0, 1→1, 2→2, 3→4, 4→7, 5→10, 6→13, 7→15, 8→3, 9→5, 10→8, 11→11, 12→6, 13→9, 14→12, 15→14. Slot positions halved: `slotNPosMs` −50 .. +50 → −25 .. +25 ms, `slotNPosCycles` −4 .. +4 → −2 .. +2, and the unit of 100 % position depth 50 ms → 25 ms, 4 → 2 cycles. `slotNLfo1Depth`, `slotNLfo2Depth` and `slotNEnvDepth` are doubled, so the modulation stays the same. A depth above 50 % is clamped to 100 % and loses reach, and a position outside the new range is clamped. |

## Randomiser

`Randomiser` (`source/Randomiser.{h,cpp}`) runs on the message thread only, when the button is clicked. It never touches the audio thread directly. It sets parameters through the normal host-notifying path, so the audio side sees ordinary parameter changes, and the existing smoothing and crossfades (window, degree, grit type, mode) keep the change free of clicks. The groups are listed in parameters.md, "Randomiser groups".

Amount `a` (0 .. 1), current normalised value `v`, a uniform random draw `r` in 0 .. 1:

- **Float and int parameters:** `v' = v + a (r − v)`. Each value moves a fraction `a` of the way towards a random target. At 100 % it is fully random, at 10 % it is a nudge, and it never leaves the range, so no clamping is needed. Because this works in normalised space, the skews apply: a sym.-skewed depth lands near zero more often than a linear draw would. Int parameters (`polyDegree`) are rounded after the formula.
- **Narrower random ranges** (slot level, drives): the target `r` is drawn inside the narrower range, and the formula is unchanged. A current value outside that range moves towards it.
- **Choices and bools:** with probability `a`, switch to one of the other entries, chosen uniformly.

The groups are one table, `Randomiser::getGroupRecords()`: per group its display name, its key in the saved settings, whether it applies per slot, its members (slot ID suffixes or parameter IDs) and its narrower ranges, each with its reason. The member order is the order of the random draws. The never-randomised list is kept apart and explicit. The coverage test checks that every parameter is in exactly one group or in that list.

Undo is one snapshot of the values before the last Randomise. It is held in the `Randomiser`, not in the state, and not in the host's undo history.

## Presets

What presets do, the file format, the folders and the session keys are in presets.md. This section covers how they are built.

### Parts

- **`presets/PresetState.h`**: the keys of the `Preset` child of the state, in the same style as `ui/EditorState.h`.
- **`presets/PresetFile.{h,cpp}`**: pure functions with no file system access, so they are easy to test.
  - Write the current parameters plus metadata to a `WaveRiderPreset` XML element.
  - Parse an XML element into metadata plus a full list of 124 values in real units. Defaults fill missing IDs, unknown IDs are dropped, values are clamped, and non-finite values become defaults.
  - Read and write a `.wrpreset` file.
- **`presets/PresetLibrary.{h,cpp}`**: runs on the message thread only. It is constructed with the user root folder (`<Documents>/Wave Rider`), so tests can point it at a temporary folder.
  - Factory presets come from the `FactoryPresets` binary data.
  - User presets come from a scan of `Presets/`, done on demand.
  - It offers the ordered list (presets.md, "Order"), next and previous, Save, Save As, Rename, Delete to trash, Import with "Name (2)", Export, and `lastAuthor` in `settings.xml`.
  - It never touches parameters. It reads and writes preset XML; `CurrentPreset` parses it (`presets::parse` with `getParameters()`) and builds it (`createXml`).
  - Moving to the trash goes through a replaceable `moveToTrash` function, so the tests don't fill the real trash.
- **`presets/CurrentPreset.{h,cpp}`** owns the current preset's identity (name, source, path), the modified flag and the load transition. The processor owns it (`currentPreset`) and passes it the APVTS and the library. Each preset action of the UI is one call: load, step, Save, Save As, Rename, Delete, Export. It also gives the identity the preset row shows (`getShownIdentity`): the preset being loaded while a load waits for the dip. The processor's `getStateInformation` and `setStateInformation` call its `writeState` and `restoreState` for the `Preset` child. After a load or a restore it calls `onValuesReplaced` on the message thread; the processor clears the Randomiser's undo there. Timing goes through `presets::Clock` (`presets/Clock.h`): `SystemClock` in the plugin, a clock the tests advance by hand.
- **`ui/PresetBar.{h,cpp}`** is the row at the top of the Global section. It calls `CurrentPreset` for the actions, and asks the library only the dialogs' questions (can Save overwrite, would a name replace a file, the last author, the subfolders). **`ui/PresetDialogs.{h,cpp}`** holds the Save As, Rename and confirm overlays, which are children of `MainPanel` and cover all of it. `MainPanel` keeps them as a stack (`ui::OverlayHost`), so a confirm can sit on top of the dialog that asked for it. File choosers use `launchAsync`; a modal loop is not allowed in a plugin.

### Folders

The user root is `File::userDocumentsDirectory` plus `Wave Rider/`. On macOS, the real home directory comes from `getpwuid (getuid())->pw_dir` instead. Inside the AUv3 sandbox, `userDocumentsDirectory` is the container's own Documents, and the sandbox exception is written for the real `~/Documents/Wave Rider/`. Using the real home in every macOS format keeps them on the same folder.

If the root can't be created or written, the library reports it as unavailable, and the ⋯ menu shows that.

### Modified flag

- An `std::atomic<bool>` in `CurrentPreset` is the truth, and the editor polls it in its existing timer.
- `CurrentPreset` listens to every parameter except `bypass`.
- `parameterChanged` sets the flag only when the new value differs from the value the last load or save set. Those values are kept in an array of atomics, one per parameter. A host echoing back a value the preset just set therefore doesn't count.
- Load and save rewrite that array and then clear the flag. Saving into the state reads the atomic; restoring from the state sets it.
- Rename changes only the identity. It doesn't save the sound, so `*` stays.

### Value precision

JUCE's range mapping works in floats and is not exact in the last bit, for presets as for sessions. The log skew computes `pow` and `log` in float, so a default of 2 ms is held as 1.9999999, and setting a parameter to its own held value can land one step off. Some held values can't be reached from any input at all, so a bit-exact round trip through real units is impossible; the APVTS's own session state has the same limit.

- **Writing** (`presets::formatValue (parameter, value)`): the shortest text, in the C locale and in fixed notation where that stays short, whose normalised value is within one float step of the parameter's. Files therefore say `2` and `0.25`, not `1.9999999` and `0.2500001`. `std::to_chars` would do the shortest float text, but libc++ only has it from macOS 13.3, and the deployment target is 10.13.
- **Reading**: digits, a fraction and an exponent only; `nan`, `inf`, hex and trailing text count as not a number. JUCE parses with `strtod` in the C locale, so a host's decimal-comma locale changes nothing.
- **Rewriting** (the factory writer, `[.writefactory]`): a value keeps its old text if that text loads to the same value, even if a shorter text exists: which text is the shortest depends on how the platform's `pow` and `log` round. Reading a value back and writing the shortest text for it can move it by one float step, so without this every run would move some values a little further. A value with new text (migrated, or a new ID) can move one step once; later runs keep it.
- **Tests** compare loaded values within 1e-6 in normalised terms, as the Randomiser undo test does.

### Load transition (the dip)

`source/presets/PresetTransition.h` is the one place for the timing: `presetFadeMs = 10` (each fade), `presetLoadTimeoutMs = 200` and `presetLoadPollMs = 5`. It also holds `presets::Transition`, the audio-side state machine. `CurrentPreset` owns the transition; the processor holds only its audio-thread side (`Transition::AudioSide`: `prepare`, `beginBlock`, `isIdle`, `advance`). The "audio is running" check reads the `presets::Clock`, once per block on the audio thread: one virtual call, with no allocation, lock or I/O.

Audio-side states: **Idle → FadingOut → Silent → Forming → FadingIn → Idle**. The dip gain multiplies the whole output after the safety clip and before the bypass crossfade, so a bypassed plugin is never dipped. The gain ramps linearly per sample over `presetFadeMs`, as a whole-sample counter, so a fade is exactly `round (presetFadeMs × rate / 1000)` samples. The audio thread only reads and writes atomics here and never allocates.

The two threads share three counters and nothing else:

- **requested**: the message thread bumps it for every load. While it is ahead of *applied*, the audio thread fades out.
- **applied**: the newest request whose values are in the parameters. When it moves on, the audio thread snaps and forms.
- **silentFor**: the newest request the audio thread has gone silent for. The message thread applies a load once this has caught up with it.

A load that is applied without waiting (bypass, no audio, a state load) bumps *requested* and *applied* together. It never waits for silence, and a fade-out still queued before it is answered by the same snap, so the output can't be left silent with nothing to apply. The audio thread reads *applied* before *requested*. A request is only applied after it was requested, so that order never takes an applied request for one still waiting.

1. **Request** (message thread, `CurrentPreset::load`). If `bypass` is on, or no block has been processed in the last `presetLoadTimeoutMs` (the audio isn't running), go straight to step 3. Otherwise keep the parsed values as the pending load, bump *requested* and start the timer.
2. **Fade out** (audio thread, at the start of a block). The audio thread fades out on the old settings, from wherever the gain is, then sets Silent and holds the gain at 0.
3. **Apply** (message thread). A `juce::Timer` in `CurrentPreset` at `presetLoadPollMs` calls `service()`. That waits for *silentFor* to reach the pending request, or for `presetLoadTimeoutMs` since the request. It then applies the pending values with `setValueNotifyingHost` inside a change gesture per parameter, so hosts that record see one edit each. After that it:
   - updates the identity and the loaded-values array, and clears the modified flag;
   - clears the Randomiser's undo (`onValuesReplaced`);
   - raises *applied*.

   If a state load raised *applied* past the pending request in the meantime, the pending values are dropped: the state load is newer.
4. **Snap** (audio thread, at the start of a block, before the parameters are read; `snapForPresetLoad`).
   - Every smoother jumps to its target, the LFOs' phase offsets included, and the next LFO sample skips the 1 ms jump limit.
   - The degree, grit-type and wet-mode crossfades complete at once, and Bias's DC blockers start again, as in a fresh instance.
   - The fits start again at the target window, rather than doing a window transition. Their history was taken with the old input gain and pre-filter, so it couldn't be kept anyway, and a fresh fit needs W samples where a transition needs W plus 10 ms.
   - The inject delays are cleared, so no old slot values play out after the fade-in.
   - The Lookback moves to its new value at once.
   - Notes, the envelope, the glide, the LFO phases, the pre-filter's state and the dry and bypass delays run on.

   The state is now **Forming**: still silent, until the sound has formed (`isFormedAfterSnap`). The fits must hold a full window W, and `lookback` samples must have passed for the dry delay. Every audible slot also needs `W + lookback + its inject offset + 9` samples (the kernel's reach plus one). Its values are right only once the fit is full, and its delay must then be filled with them up to its read point. The inject offset is the slot's current one, limited to `−lookback .. +50 ms`.
5. **Fade in** over `presetFadeMs`.

A new request during a dip replaces the pending values. If the fade-in has already started, it fades out again from the current gain. A request during Forming fades out from 0, so it goes Silent at once.

**`setStateInformation`** (any thread) must apply the state before it returns, so it can't wait for a fade-out. It replaces the state and restores the identity and the flag, then bumps *requested* and *applied* together. That is a cut to silence at the next block, then Forming and a fade-in. It clears the Randomiser's undo directly on the message thread; from any other thread it goes through an `AsyncUpdater` in `CurrentPreset`. That is the same as `MessageManager::callAsync`, but safe when the processor is deleted first. Host state loads during playback are rare, so the cut is accepted.

**`prepareToPlay`** snaps everything anyway. An applied load therefore needs no Forming, and the dip is Idle afterwards. A load that is still waiting finds the dip Silent, so the timer applies it at its next tick.

A change of `lookback` changes the reported latency through the existing mechanism. The dip is silent while the host re-compensates.

The tests are in `tests/PresetDipTests.cpp` (tag `[dip]`).

### Factory presets in the build

The files are in `presets/factory/*.wrpreset` in the repo. They are built with `juce_add_binary_data (FactoryPresets HEADER_NAME FactoryPresets.h NAMESPACE FactoryPresets SOURCES …)`, globbed with `CONFIGURE_DEPENDS`, and linked to `SharedCode`. Binary data names are mangled, so a factory preset's name is the `name` attribute in the file.

### macOS sandbox (AUv3)

These options go on `juce_add_plugin`:

```cmake
APP_SANDBOX_ENABLED TRUE
APP_SANDBOX_OPTIONS com.apple.security.files.user-selected.read-write com.apple.security.device.audio-input
APP_SANDBOX_FILE_ACCESS_HOME_RW "/Documents/Wave Rider/"
```

They apply to the AUv3 and to the Standalone app that contains it. The Standalone therefore needs `device.audio-input` for its audio input. AU, VST3 and CLAP run inside the host's process, which ignores their entitlements.

The AUv3 is not built in 0.1.0 (see roadmap.md). The options stay in place for when it returns. Loading it on a Mac is a release check (development.md, "Mac release check").

What JUCE's CMake does with them (see `JUCE/extras/Build/CMake/JUCEUtils.cmake`):

- juceaide writes `<target>.entitlements` for each bundle. JUCE hands it to the signing step only as `XCODE_ATTRIBUTE_CODE_SIGN_ENTITLEMENTS`, so **only the Xcode generator signs with the entitlements**. A Ninja or Makefile build on macOS writes the file but signs without it.
- JUCE puts the AUv3 inside the Standalone app only through `XCODE_EMBED_APP_EXTENSIONS`, which is Xcode-only as well. With Ninja, the `.appex` is not inside `Wave Rider.app`, and macOS only registers an AUv3 found inside an app that has been opened once.
- The AUv3 gets `com.apple.security.app-sandbox` even without `APP_SANDBOX_ENABLED`. The options above add the file and audio exceptions.

So the AUv3 has to be built with `-G Xcode`. The CI workflow (`build_and_test.yml`) builds macOS with Ninja. With signing secrets, its Codesign step signs the Standalone with the entitlements file JUCE wrote, and the plugins without. Building the AUv3 needs the Xcode generator in CI first.

## JUCE modules and build

- `SharedCode` links `juce_audio_utils`, `juce_audio_processors`, `juce_dsp` (state-variable filter for the pre-filter), `juce_gui_basics`, `juce_gui_extra` and `melatonin_inspector`.
- No WebView, no curl (`JUCE_WEB_BROWSER=0`, `JUCE_USE_CURL=0`).
- `CMakeLists.txt` globs `source/**/*.cpp|h` and `tests/**/*.cpp|h` with `CONFIGURE_DEPENDS`, so new files need no CMake change.
- Formats: Standalone, VST3, AU, and CLAP through clap-juce-extensions. The AUv3 returns in a later version (roadmap.md).
- A `FactoryPresets` binary data target from `presets/factory/*.wrpreset` (see "Presets"), and the macOS sandbox options for the AUv3.
- FFAL in `tests/reference/ffal/` is compiled only into the `Tests` target, with warnings off.
- Release builds use fast math (`-Ofast`, `/fp:fast`), except `source/dsp/PolyFit.cpp` and FFAL on MSVC: they use `/fp:precise`, so the fit runs its recurrences in source order and matches FFAL within 1e-9, as with GCC and Clang.
- `WAVE_RIDER_LTO` (THIN, FULL or OFF) sets link-time optimisation for Release builds. THIN is the default: ThinLTO on Clang, `-flto=auto` on GCC (parallel LTRANS jobs), `/GL /LTCG` on MSVC. CI uses OFF for fast branch and PR builds.

## Source layout

```
source/
  PluginProcessor.{h,cpp}     APVTS, processBlock orchestration, state
  PluginEditor.{h,cpp}        top-level editor
  Parameters.{h,cpp}          IDs and createParameterLayout()
  ParameterBindings.{h,cpp}   the raw parameter values of a slot, LFO or envelope, read into their DSP settings
  Randomiser.{h,cpp}          grouped randomisation with undo (message thread)
  dsp/PolyFit.{h,cpp}         allocation-free sliding-window fit
  dsp/FitPair.{h,cpp}         A/B fits, window transition, drift refresh
  dsp/DegreeFade.h            the degree crossfade, shared by all channels
  dsp/EvalSlot.{h,cpp}        position/inject/gain smoothing, evaluate, inject
  dsp/InjectDelay.{h,cpp}     per-slot delay read at L + q with a windowed-sinc kernel
  dsp/SampleDelay.h           whole-sample delay for the dry and bypass paths
  dsp/ModSources.{h,cpp}      LFOs, ADSR, note stack, glide
  dsp/PeakCut.{h,cpp}        bell cut at the fit's peak, on the sum of the slots
  dsp/LogGlide.h              corner-free smoother for the pre-filter's cutoff
  dsp/Shaper.{h,cpp}          drive, grit function table, tanh, DC blocker
  dsp/ScopeSnapshot.h         the scope's moment and snapshot, the audio → editor exchange
  dsp/ScopeCapture.{h,cpp}    the scope's input ring, capture timing, viewer count and exchange
  ui/OceanLookAndFeel.{h,cpp} colours and drawing of knobs, buttons, boxes
  ui/Controls.{h,cpp}         Knob, Choice, WheelBox, Toggle (each owns its attachment), Section, icons
  ui/KnobSlider.{h,cpp}       a knob's slider: drag, fine drag, wheel, click to type a value
  ui/ValueEntry.{h,cpp}       the text field to type a value
  ui/WheelSteps.{h,cpp}       the mouse wheel: step per kind of parameter, notches, gesture
  ui/FocusRequest.{h,cpp}     keyboard focus that survives a Linux host's focus delay
  ui/ScopeView.{h,cpp}        the scope feed, its axes, and the Live, Step and Off views
  ui/SlotRow.{h,cpp}          the slot matrix: one row per slot
  ui/Sections.{h,cpp}         header, global, scope, tone and modulation sections
  ui/RandomControls.{h,cpp}   Randomise, Undo and the options call-out
  ui/MainPanel.{h,cpp}        everything, laid out at 1200 × 610
  ui/EditorState.h            keys of the editor's settings in the state
  ui/PresetBar.{h,cpp}        the preset row at the top of the Global section
  ui/PresetDialogs.{h,cpp}    Save As, Rename and confirm overlays
  ui/NoteLight.{h,cpp}        the light that flashes on a note-on
  ui/RoutingHint.{h,cpp}      the one-time MIDI routing hint per host
  presets/PresetState.h       keys of the Preset child in the state
  presets/PresetFile.{h,cpp}  .wrpreset write/parse (no file system)
  presets/PresetLibrary.{h,cpp} factory + user presets, order, file operations
  presets/PresetTransition.h  the dip's timing constants and state machine
  presets/CurrentPreset.{h,cpp} identity, modified flag, preset actions, the dip's message side
  presets/Clock.h             the clock for the load timeout (SystemClock)
tests/
  reference/ffal/             FFAL 1.1, unmodified; test reference only
```
