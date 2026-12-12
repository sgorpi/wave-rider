# Wave Rider — Development

How to build, test, maintain and release Wave Rider. What the plugin does is in [brief.md](brief.md); how it works is in [architecture.md](architecture.md).

## Build

```bash
git clone --recursive https://github.com/sgorpi/wave-rider.git
cd wave-rider
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j 8
```

- Forgot `--recursive`? Run `git submodule update --init --recursive`.
- The plugins are in `build/WaveRider_artefacts/Release/` (`VST3/`, `AU/`, `CLAP/`, `Standalone/`). With `COPY_PLUGIN_AFTER_BUILD`, VST3 and AU are also copied to your user plugin folders.
- Linux needs JUCE's dependencies: see the `apt-get install` line in `.github/workflows/build_and_test.yml`.
- `-DWAVE_RIDER_LTO=OFF` skips link-time optimisation for much faster links while you work. The default is `THIN` (architecture.md, "JUCE modules and build").
- Limit `-j` to what your memory allows: a bare `-j` with Makefiles starts every compile at once.

## Test

```bash
./build/Tests                       # all tests
./build/Tests "[polyfit]"           # one tag
./build/Tests --list-tags           # every tag
ctest --test-dir build --output-on-failure
pluginval --strictness-level 10 --validate "build/WaveRider_artefacts/Release/VST3/Wave Rider.vst3"
```

A change is done when the tests pass and pluginval passes. pluginval prints no success line; go by its exit code.

`./build/Benchmarks` times start-up and one 512-sample stereo block (about 0.32 ms at 48 kHz with four modulated slots at degree 8 and both shapers on Bias).

### Hidden helpers in the test binary

Tags that start with `.` do not run by default. Run them by tag:

| Tag | What it does |
|-----|--------------|
| `[.survey]` | Prints the error of `PolyFit` against a direct least-squares solve, per degree and window age. The numbers in architecture.md, "Numerical accuracy of the recursive update", come from it. |
| `[.fitsurvey]` | Prints the drift of `FitPair` with and without the refresh. |
| `[.factorylevels]` | Prints each factory preset's RMS against Init and its peak, on noise and on a sweep. A help for balancing levels by ear. |
| `[.writefactory]` | Rewrites the factory presets. See "Changing a factory preset". |
| `[.prefiltersweep]` | Prints the high-frequency artifacts of fast pre-filter sweeps, per degree, position and block size. See architecture.md, "Pre-filter". |
| `[.screenshot]` | Writes `docs/images/wave-rider.png` for the README: Tidal Flange on a sawtooth chord, at 2× (2400 × 1220). Run it from the repository root. |
| `[.layoutshot]` | Renders the editor with a few slots on to `$WAVE_RIDER_SCREENSHOT` (a `.png` path). `WAVE_RIDER_SCREENSHOT_SCALE=2` for a sharper image; `WAVE_RIDER_SCREENSHOT_OVERLAY=saveas`, `rename` or `replace` opens that preset overlay; `scope` opens the large scope, `random` the randomiser options, `value` the value entry on Slot 1's LFO 1 depth. `WAVE_RIDER_SCREENSHOT_SCOPE_MODE=Live`, `Step` or `Off` picks the scope's view. |
| `[.golden-write]` | Writes the golden render reference. See "Golden render". |
| `[.golden]` | Compares the output with the golden render reference. See "Golden render". |

### Golden render

A safety net for refactors that must not change the sound. `tests/GoldenRenderTests.cpp` renders fixed cases from a fixed input (seeded noise plus a sine sweep, 48 kHz, stereo) at block sizes 512 and 437:

- every factory preset for 2 s, with MIDI notes;
- a scripted run: degree changes (at block size 437, one during the degree crossfade), window, Lookback, bypass on and off, Peak Cut and Tame on;
- preset loads during playback (the dip), with the load serviced between blocks;
- a scope opened partway, closed and opened again. Every published snapshot is dumped.

Use it like this:

1. Before the refactor, on the commit it starts from: `./build/Tests "[.golden-write]"`. This writes the raw output (float32) to `build/golden-reference/`, next to the test binary. The reference is not in the repository.
2. After each step: `./build/Tests "[.golden]"`. It compares byte for byte and reports the case and the first differing sample (or snapshot).

The rule is strict: any difference, even in the last bit, is a bug in the refactor. Do not write a new reference to make it pass. A change that is meant to alter the sound is not a refactor; the golden render does not apply to it.

If `build/` was wiped, check out the starting commit, build, write the reference, and return.

### Test helpers

In `tests/helpers/`:

- `ParameterHelpers.h`: `setParam` (in real units, as a host), `getParam` (the raw value the audio thread reads), `realValue` (converted back from the normalised value) and `stateOf` (the saved state). They take a `PluginProcessor`, a `ParameterFixture` or an APVTS. Also the parameter counts `numParameters` and `numPresetParameters`; ParametersTests checks the layout against them.
- `ParameterFixture.h`: a processor with only the parameter layout and its APVTS, and the preset parameter list. For tests that process no audio.
- `ManualClock.h`: a `presets::Clock` that stands still until the test advances it. Give it to a `PluginProcessor` (second constructor) or a `CurrentPreset`, so the preset load timeout and the "audio is running" check do not depend on how fast the test runs.
- `AllocationCounter`: counts heap allocations in a scope, for the real-time rule.
- `test_helpers.h`: `runWithinPluginEditor`.

## Maintenance recipes

### Changing a factory preset

Each factory preset was signed off by ear. Change one only on purpose.

1. In the editor, load the preset, tune it, and Save As under the same name, with your author name.
2. Copy `~/Documents/Wave Rider/Presets/<name>.wrpreset` over `presets/factory/<name>.wrpreset`.
3. Normalise the files: `WAVE_RIDER_FACTORY_DIR=$PWD/presets/factory ./build/Tests "[.writefactory]"`. Values that load unchanged keep their text, so a second run changes nothing (architecture.md, "Value precision").
4. Rebuild: the factory presets are compiled in.
5. Delete the user copy, so the menu doesn't list the name twice.

To add a preset, do the same with a new name and raise `factoryPresetCount` in `tests/FactoryPresetTests.cpp`. The new file must pass the `[factory]` tests: all 124 IDs, an author, a comment, a unique name, and finite output below the safety clip on full-scale noise and on a sweep.

### Adding a parameter

Parameter IDs are a contract ([parameters.md](parameters.md)). Add, never rename or re-range.

1. Add the ID and its range to `source/Parameters.{h,cpp}` and to parameters.md.
2. Read it through a cached raw pointer, never by ID on the audio thread. A slot, LFO or envelope parameter goes into its binder in `source/ParameterBindings.{h,cpp}` (a pointer, a line in `bind` and one in `read`) and gets a row in `tests/ParameterBindingsTests.cpp`. A global parameter gets its own pointer in `PluginProcessor`.
3. Give it a control in the editor (component ID = parameter ID), and put it in a randomiser group (the table in `Randomiser::getGroupRecords`) or in the never-randomised list.
4. Raise `numParameters` in `tests/helpers/ParameterHelpers.h`. `numPresetParameters` (no `bypass`) follows from it.
5. Run the writer (`[.writefactory]`) so every factory preset gets the new ID at its default, and rebuild.

Changing a default also needs the writer: Init is written from the defaults.

### Changing what a stored value means

Reordering a choice list, or changing a range or unit, changes the meaning of values in saved sessions and presets. Do it only with the owner's agreement (the IDs are a contract).

1. If the current `stateMigration::currentVersion` was already released, raise it. Changes between two releases share one version.
2. Add the step to `migrate (Values&, int)` in `source/StateMigration.cpp`. It works on real values by ID; the caller clamps to the new ranges afterwards.
3. Test that a session and a preset of the old version give the same result after loading (`tests/StateMigrationTests.cpp`).
4. Migrate the factory presets: they must say the new version and sound the same. The writer (`[.writefactory]`) does this, because it loads each file through the migration.
5. Add the version to architecture.md, "State versions", and note in the changelog what host automation of the changed parameters does now.

## Findings worth keeping

Short notes from building the plugin. Each points to where the design is described.

**Fit engine**
- The recursive fit drifts with every window length it runs; the refresh hands over to a fresh fit every window. Measure with `[.survey]` and `[.fitsurvey]`. architecture.md, "Changing the window, and numerical drift".
- Degree changes need no new fit: lower degrees are the first coefficients of the degree-8 fit. architecture.md, "The fit engine".

**Audio thread**
- MIDI is read from the raw bytes; building a `juce::MidiMessage` from a long SysEx allocates. architecture.md, "Per-sample vs per-block".
- The inject offset is a read-side delay with a 16-tap windowed sinc. A linear scatter-write aliased at about −20 dB at 10 kHz as soon as the offset moved. architecture.md, "Definitions".
- The LFO slew lands exactly on its target once the step is within the limit. Without that, two instances reaching the same phase by different paths differ in the last bit, and "the same passage gives the same output" can't be tested exactly. architecture.md, "LFO phase and the transport".
- A slot beyond the window turns any corner in the pre-filter's movement into a click: coefficient steps, the start and stop of a linear ramp, the corners of the 18–20 kHz blend. Measure with `[.prefiltersweep]`. architecture.md, "Pre-filter".
- The fit's peak is steeper than a second-order resonance, so Peak cut's bell is wider than the peak, fitted so that −12 dB really lowers the peak by 12 dB. architecture.md, "Peak cut".
- A shaper uses `tanh (s v) / s` rather than `tanh (g v)`, so 0 dB drive is exactly transparent. architecture.md, "Shapers".
- The slot ceiling uses `T = 16 · 10^((dB − 24) / 20)`, not a plain dB conversion, so the default is bit-identical to the ±16 safety clamp. parameters.md, "Ceiling".
- Values are not bit-exact through a preset or a session: JUCE's range mapping works in floats. Compare within 1e-6 normalised, and bools through `getRawParameterValue`. architecture.md, "Value precision".

**Editor**
- Call `setLookAndFeel` after the panel is added. A child added later is not told about the change and keeps default-look text boxes. A component that joins the editor later (the randomiser options, when the call-out opens) calls `sendLookAndFeelChange()` from `parentHierarchyChanged()`.
- `Button::triggerClick()` clicks asynchronously. Let the message loop run before checking what the click did.
- A member that a `ParameterWatcher` callback sets must be declared before the watcher, or its default initialiser overwrites the value from the initial callback.
- `Path::isEmpty()` is still true after `startNewSubPath`.
- A non-ASCII literal such as `"°"` trips JUCE's ASCII assertion in `juce::String (const char*)`. Use `juce::CharPointer_UTF8`.
- JUCE 8's `PopupMenu` items have no tooltips. Preset menu items are custom items with their own `TooltipWindow`.
- Linux hosts: a plugin window gets the X input focus only some time after the click, and until then `grabKeyboardFocus()` is dropped. `Overlay::requestFocus` asks again every 15 ms for a second. Checked in Bitwig and on Xvfb with `xdotool`.
- `TextEditor::setText` notifies asynchronously, so a button's enabled state can lag the text. Dialogs check the text themselves on confirm.

**Tests**
- Catch2 splits a test-name filter at commas. Leave commas out of test names.
- A test buffer that is not a whole number of blocks overruns in a `for (done += 256)` loop without `jmin`, and glibc aborts on the next free. Under ctest this looks like a hang.
- Under valgrind, "Mismatched free() / delete" comes from the `operator new` replacement in `tests/helpers/AllocationCounter.cpp` and is harmless. Look for "Invalid read/write" instead.
- Keep expected test levels below the ±2.0 safety clip.
- pluginval reads the latency before `prepareToPlay`, so it reports 0 even with Lookback on. The unit test "Reported latency equals the Lookback setting" covers it.

## Releasing

### A new version

1. Set the version in `VERSION`.
2. Add a `## <version>` section at the top of `CHANGELOG.md`. The release notes are taken from it.
3. Re-take the screenshot if the editor changed: `./build/Tests "[.screenshot]"` from the repository root.
4. Commit, then tag and push: `git tag v<version> && git push origin v<version>`.
5. CI builds, tests and packages on all three platforms. The release job writes `SHA256SUMS`, signs it as `SHA256SUMS.asc`, and creates a pre-release with the installers.
6. Download each asset and check: `sha256sum -c SHA256SUMS` and `gpg --verify SHA256SUMS.asc SHA256SUMS`.

CI makes a **full build** (LTO, universal macOS) on tags, on pushes to `main`, and on a manual run with `full_build`. Other branches and pull requests get a **fast build** (no LTO, macOS arm64 only); their artefacts are named with `-noLTO` and are not for release.

### Secrets

Every signing step runs only when its secrets exist; without them CI builds unsigned installers and stays green.

| Purpose | Secrets |
|---------|---------|
| `SHA256SUMS.asc` | `GPG_SIGNING_KEY` (the armoured secret signing subkey), `GPG_PASSPHRASE` |
| macOS codesign and notarization | `DEV_ID_APP_CERT`, `DEV_ID_APP_PASSWORD`, `DEV_ID_INSTALLER_CERT`, `DEV_ID_INSTALLER_PASSWORD`, `DEVELOPER_ID_APPLICATION`, `DEVELOPER_ID_INSTALLER`, `NOTARIZATION_USERNAME`, `NOTARIZATION_PASSWORD`, `TEAM_ID` |
| Windows (Azure Trusted Signing) | `AZURE_TENANT_ID`, `AZURE_CLIENT_ID`, `AZURE_CLIENT_SECRET`, `AZURE_ENDPOINT`, `AZURE_CODE_SIGNING_NAME`, `AZURE_CERT_PROFILE_NAME` |

### The release signing key

The public key is `packaging/wave-rider-signing-key.asc`. The release job checks every signature against it.

- Primary key `5A94 9FF0 2445 37DF 6A33  B48F CC24 DB34 A8EC 6033` (certify only, kept offline), expires 2029-11-27.
- Signing subkey `4835 9335 836E D074 29C1  6D16 22A1 CBC4 D2A8 A629`, expires 2028-11-27. Only this subkey is in the CI secret.

Before the subkey expires, on the machine with the primary key:

```bash
PRIMARY=5A949FF0244537DF6A33B48FCC24DB34A8EC6033
SUB=48359335836ED07429C16D1622A1CBC4D2A8A629
gpg --quick-set-expire $PRIMARY 2y            # if the primary expires soon too
gpg --quick-set-expire $PRIMARY 2y $SUB
gpg --armor --export $PRIMARY > packaging/wave-rider-signing-key.asc
gpg --armor --export-secret-subkeys "$SUB!" > /tmp/wr-ci-subkey.asc
gh secret set GPG_SIGNING_KEY -R sgorpi/wave-rider < /tmp/wr-ci-subkey.asc
shred -u /tmp/wr-ci-subkey.asc
```

Commit the new public key, so the README's verify step and the release job use it.

### Mac release check

Nobody has run Wave Rider on a Mac yet. Before macOS counts as supported, check a CI build on a real Mac:

- The pkg installs; the AU passes `auval -v aumf Wvrd Sgor`; VST3, AU, CLAP and Standalone load in a host and make sound.
- The preset menu shows user presets saved from another format, and Import, Export and Show preset folder work.
- Knobs and drop-downs, in a host:
  - Cmd and Shift both give a fine drag, and Cmd + click and Shift + click open the value box.
  - The value box takes the keyboard: type a value, Return sets it, Escape cancels.
  - One click of a mouse wheel is one step. Shift + wheel gives the fine step in the same direction.
  - A trackpad scroll steps evenly and stops with the fingers. Natural scrolling goes the same way on knobs and drop-downs.

On Windows, check the same knob and drop-down points with Ctrl in place of Cmd, also with a high-resolution wheel.

For the AUv3 (when it returns, see [roadmap.md](roadmap.md)): build with `-G Xcode` (architecture.md, "macOS sandbox (AUv3)"), then:

- `codesign -d --entitlements - "Wave Rider.app/Contents/PlugIns/Wave Rider.appex"` lists `app-sandbox`, `files.user-selected.read-write`, `device.audio-input` and the home-relative exception for `/Documents/Wave Rider/`.
- After opening `Wave Rider.app` once, `pluginkit -m -v | grep -i waverider` lists the extension, and `auval -a` lists Wave Rider.
- In Logic and GarageBand: the preset menu shows user presets saved from the VST3 or AU, Save As from the AUv3 appears in `~/Documents/Wave Rider/Presets/`, and Import and Export work through the system file chooser. If the sandboxed AUv3 can't reach the folder, ship it without the exception and document Import/Export as its way to move presets.
