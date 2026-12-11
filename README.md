<img src="packaging/icon.png" alt="Wave Rider icon" width="96" align="left">

# Wave Rider

An audio effect that fits a polynomial to the incoming sound and plays it back from the past or the future.

<br clear="left">

![Wave Rider](docs/images/wave-rider.png)

## What it does

Wave Rider follows your sound with a smooth curve: a polynomial fitted to the last few milliseconds. It plays that curve instead of the sound itself. Read from the recent past, the curve is a soft, rounded copy of the input. Read from the future, it becomes a guess that overshoots, so you get bright, unstable, predictive distortion that reacts to how fast the sound moves. Move the read positions with LFOs, envelopes or a MIDI note, and you get flanger-, comb- and formant-like motion that is shaped by the waveform itself.

## Features

- Four evaluation slots, each reading the curve at its own position in the past or the future, in milliseconds or in cycles of the played MIDI note.
- Each slot can place its result earlier or later in the output: vibrato and Doppler-like slides.
- Two LFOs (tempo sync, locked to the song position), two envelopes with curves, and MIDI note tracking with glide.
- Two shapers with drive and grit (Bias, Foldback, Bit Crush), a hard clip, and Residual mode: only what the curve could not follow.
- A scope with two views: the input and the fitted curve with where each slot reads (Live), and how the fit follows a step (Step).
- Every control on one page. The slots are rows that line up, so a knob sits in the same place in each slot. The editor scales from 75 % to 200 %.
- 33 factory presets, user presets shared by all plugin formats, and a randomiser with undo.
- A fixed safety clip: no setting can blow up your speakers.
- VST3, AU, CLAP and Standalone for Linux, macOS and Windows.

## Download and install

**Status: 0.2.0, a pre-release.** It is developed and played on Linux. CI builds and tests it on Linux, macOS and Windows, but the macOS build is not yet tested on a real Mac. There is no AUv3 yet, and the installers are not code-signed.

Download from the [releases page](https://github.com/sgorpi/wave-rider/releases).

**macOS** (`WaveRider-0.2.0-macOS.pkg`): the package is not signed, so macOS blocks it at first. Either run `xattr -d com.apple.quarantine WaveRider-0.2.0-macOS.pkg` before opening it, or open it once, then go to System Settings → Privacy & Security and click "Open Anyway". The installer puts the plugins in `/Library/Audio/Plug-Ins/` and the app in `/Applications`.

**Windows** (`WaveRider-0.2.0-Windows.exe`): SmartScreen warns about an unknown publisher. Click "More info", then "Run anyway". The installer puts the VST3 in `C:\Program Files\Common Files\VST3`, the CLAP in `C:\Program Files\Common Files\CLAP`, and the app in `C:\Program Files\Sgorpi\Wave Rider`.

**Linux** (`WaveRider-0.2.0-Linux.tar.gz`, x86_64): unpack it and copy the plugins:

```bash
tar -xzf WaveRider-0.2.0-Linux.tar.gz
cd WaveRider-0.2.0-Linux
mkdir -p ~/.vst3 ~/.clap
cp -r "Wave Rider.vst3" ~/.vst3/
cp "Wave Rider.clap" ~/.clap/
```

The Standalone app is the file `Wave Rider` in the same folder.

Your presets are kept in `~/Documents/Wave Rider/Presets` on every system.

### Check the download

Each release has a `SHA256SUMS` file and its signature, `SHA256SUMS.asc`. In the folder with the downloads:

```bash
sha256sum -c --ignore-missing SHA256SUMS
gpg --import wave-rider-signing-key.asc      # from packaging/ in this repository
gpg --verify SHA256SUMS.asc SHA256SUMS
```

The signature must be "Good" and come from this key: `5A94 9FF0 2445 37DF 6A33  B48F CC24 DB34 A8EC 6033` (Wave Rider release signing). On macOS, use `shasum -a 256 -c` in place of `sha256sum -c`.

## Mouse and keys

"Cmd/Ctrl" is Cmd on macOS and Ctrl on Windows and Linux. Shift does the same.

- **Drag** a knob up or right to raise it. 250 pixels cover the whole range.
- **Fine drag**: hold Cmd/Ctrl or Shift while you drag. The knob moves ten times slower. You can press or release the key mid-drag.
- **Mouse wheel**: one notch is one clean step in the knob's unit: 0.5 dB, 0.5 %, 0.05 ms on Position, 0.1 ms on Inject, 0.01 cycles, a semitone on Hz and time knobs, 22.5° on Phase. Hold Cmd/Ctrl or Shift for a tenth of the step. Phase wraps round; the other knobs stop at their ends. A scroll is one undo step in the host.
- **Mouse wheel on a drop-down**: one item per notch. Lookback ignores the wheel, because it changes the latency.
- **Type a value**: click the value under a knob, or Cmd/Ctrl or Shift + click the knob. Return or a click outside sets it; Escape cancels. Hz knobs take `k` (`1.5k`).
- **Double-click** a knob to return it to its default.

## Scope

The scope sits under the global knobs. The menu at its top left picks what it shows; the button at its top right opens a large view over the modulation section.

- **Live**: the input around the fitted curve. The thick line is the fit over its window; the thin line is where it extrapolates. A dot marks where each slot reads, a diamond where its value lands in the output. Right of the centre, in a lighter tint, is the input that came after the fit, so you can see how well a slot reading the future predicts it. Rate (in the large view) sets how often the wave redraws, from every 2 seconds to 30 times a second; the markers always move smoothly.
- **Step**: the fit of a still step, two thirds into the window. It shows how much the fit smooths and overshoots at each degree, and where each slot reads on it.
- **Off**: no scope. The plugin takes no scope data and the editor draws nothing, which saves CPU.

The time axis follows how far the slots' modulation can reach, not where they are now, so it stays still while an LFO sweeps.

## MIDI notes

Wave Rider is an audio effect that also takes MIDI notes. Notes drive the Note mode of the slots, the envelopes, and the note restarts of the LFOs. Without notes it works as a plain effect. The light next to NOTE in the Modulation section flashes on every note that arrives.

In Bitwig and Reaper, notes reach an effect on an instrument track by default. In Cubase and Studio One, route a MIDI track to the plugin. Live, Logic and FL Studio need the steps below; the first time the editor opens in one of them, it shows them as well.

**Ableton Live** does not send MIDI to audio effects in the usual way. To play Wave Rider with notes:

1. Put Wave Rider as the first effect on its own audio track, and send the sound to process to that track.
2. On a MIDI track, set "MIDI To" to that audio track, and choose Wave Rider in the box below it.

See also [this thread](https://www.reddit.com/r/ableton/comments/18nj4oz/vst_effect_plugins_not_detecting_midi_input/).

**Logic Pro** sends notes only to MIDI-controlled effects, which is the type the Wave Rider AU has:

1. On an instrument track, load Wave Rider in the instrument slot, under AU MIDI-controlled Effects.
2. Choose the audio to process in the Side Chain menu at the top of the plugin window.
3. Play or record the notes on that track.

**FL Studio** sends notes to an effect through a MIDI port:

1. In the plugin wrapper's settings (the gear icon), set a MIDI input port.
2. Add a MIDI Out channel, set its port to the same number, and play the notes there.

## Build from source

You need CMake 3.25 or newer and a C++23 compiler (recent GCC, Clang, Xcode or Visual Studio 2022). On Linux, install JUCE's dependencies first (the list is in `.github/workflows/build_and_test.yml`).

```bash
git clone --recursive https://github.com/sgorpi/wave-rider.git
cd wave-rider
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j 8
./build/Tests
```

The plugins are in `build/WaveRider_artefacts/Release/`. [docs/development.md](docs/development.md) has the test tags, the hidden helpers (`[.screenshot]`, `[.writefactory]`, ...), maintenance recipes and the release steps.

## Documentation

- [Brief](docs/brief.md): what the plugin does and why.
- [Parameters](docs/parameters.md): every parameter, its range and default.
- [Presets](docs/presets.md): the preset format, folders and factory set.
- [Architecture](docs/architecture.md): the signal chain, the fit engine and the maths.
- [Development](docs/development.md): building, testing, maintenance and releasing.
- [Roadmap](docs/roadmap.md): what comes next.
- [AGENTS.md](AGENTS.md): a guide for coding agents.

## Credits

- **FFAL**, the Fast Function Approximation Library, by Dr. Thiemo Gruber and Peter Rudolph, Intelligent Embedded Systems, University of Kassel (2013). Wave Rider's fit (`source/dsp/PolyFit.*`) is a port of its `OrthogonalPolynomialSlidingWindow`, and FFAL 1.1 is the reference in the tests ([tests/reference/ffal/](tests/reference/ffal/README.md)). The algorithms are from:
  - E. Fuchs, "Schnelle Quadratmittelapproximation in gleitenden Zeitfenstern mit diskreten orthogonalen Polynomen", Ph.D. thesis, Universität Passau, 1999.
  - E. Fuchs, T. Hanning, O. Schwarz, "An Update Algorithm for Fourier Coefficients", EUSIPCO 2004, pp. 1509–1512.
  - E. Fuchs, T. Gruber, J. Nitschke, B. Sick, "Online Segmentation of Time Series Based on Polynomial Least-Squares Approximations", IEEE TPAMI 32(12), pp. 2232–2245, 2010.
- [JUCE](https://juce.com), the audio plugin framework.
- [Pamplejuce](https://github.com/sudara/pamplejuce) by Sudara Williams: the CMake and CI template this project started from (MIT licence).
- [clap-juce-extensions](https://github.com/free-audio/clap-juce-extensions) for the CLAP format.
- [melatonin_inspector](https://github.com/sudara/melatonin_inspector) by Sudara Williams, for inspecting the UI while developing.

## Licence

Wave Rider is free software: you can redistribute it and change it under the terms of the GNU General Public License, version 3 or (at your option) any later version. See [LICENSE](LICENSE).

- `source/dsp/PolyFit.*` is derived from FFAL and is under the GNU Lesser General Public License, version 3 only ([COPYING.LESSER](COPYING.LESSER)).
- `tests/reference/ffal/` is FFAL 1.1, unmodified, under LGPL-3.0. Only the tests use it.
- The released plugins also contain JUCE, which is used under the GNU Affero General Public License, version 3. GPLv3 (section 13) allows this combination; the JUCE part keeps its AGPLv3 terms.

There is no warranty.

Issues and pull requests are welcome.
