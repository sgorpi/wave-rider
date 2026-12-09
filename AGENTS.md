# Wave Rider — guide for coding agents

Read README.md first for what the plugin is and how to build it. This file adds what an agent needs to change the code safely.

## Repository layout

Based on the [Pamplejuce](https://github.com/sudara/pamplejuce) template.

```
source/              plugin code (globbed into the SharedCode target)
  dsp/               real-time DSP: PolyFit, FitPair, EvalSlot, InjectDelay, ModSources, Shaper, ...
  ui/                native JUCE editor (OceanLookAndFeel, MainPanel, sections, scope)
  presets/           preset file format, library, current preset, load transition
tests/               Catch2 tests (globbed into the Tests target)
  helpers/           test helpers (allocation counter, ...)
  reference/ffal/    FFAL 1.1, unmodified, LGPL-3.0; test reference for PolyFit only
benchmarks/          Catch2 benchmarks
presets/factory/     factory presets (.wrpreset), compiled in as binary data
packaging/           icon, installer scripts, release signing key
docs/                design docs (see below)
cmake/               submodule: Pamplejuce cmake includes — do not edit
modules/             submodules: clap-juce-extensions, melatonin_inspector
JUCE/                submodule: JUCE, pinned
```

New `.cpp`/`.h` files under `source/` or `tests/` need no CMake change (globs with `CONFIGURE_DEPENDS`).

## Docs

- `docs/brief.md` — what the plugin does and why.
- `docs/parameters.md` — every parameter ID, range, default and smoothing. **This is the contract.** Do not rename, re-range or drop an ID: sessions and presets depend on it.
- `docs/architecture.md` — signal chain, definitions (position, inject offset), the fit engine, safety, presets internals.
- `docs/presets.md` — the preset file format, folders and librarian behaviour.
- `docs/development.md` — build/test commands, test helpers, maintenance recipes, findings, releasing.
- `docs/roadmap.md` — planned and deferred work.

If a change alters behaviour described in a doc, update the doc in the same commit.

## Build and test

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j 8
./build/Tests                      # all tests
./build/Tests "[polyfit]"          # one tag; ./build/Tests --list-tags for all
pluginval --strictness-level 10 --validate "build/WaveRider_artefacts/Release/VST3/Wave Rider.vst3"
```

A change is done when the tests pass and pluginval passes. Hidden helper tags (`[.writefactory]`, `[.screenshot]`, ...) are described in `docs/development.md`.

## Rules

### Real-time code
- Nothing in `processBlock` or the code it calls may allocate, lock, or do I/O. Allocate in `prepareToPlay`. Tests check this with `tests/helpers/AllocationCounter`.
- Keep the safety guards described in architecture.md, "Safety" (slot clamp, non-finite handling, ±2.0 output clip, `ScopedNoDenormals`).
- Read parameters through cached raw pointers, not by ID lookup on the audio thread. The processor holds them: the globals as its own members, the slot, LFO and envelope parameters in binders (`source/ParameterBindings.{h,cpp}`).

### Licence headers
Every own source file starts with:
```cpp
/*  Wave Rider — <one-line description of the file>
    Copyright (C) 2026 Hedde Bosman
    SPDX-License-Identifier: GPL-3.0-or-later
*/
```
Exceptions:
- `source/dsp/PolyFit.{h,cpp}` are derived from FFAL and are `LGPL-3.0-only` with both copyrights. Keep that header.
- `tests/reference/ffal/` is third-party code. Do not edit, reformat or add headers. It is compiled with warnings off.

### Factory presets
- Do not retune factory presets without the owner's agreement; each was signed off by ear.
- After adding a parameter or changing a default, rewrite the factory files with the writer (see `docs/development.md`) and rebuild: the files are compiled in.

### Style
- Formatting: `.clang-format` (JUCE style). C++23 for the plugin, C++20 for tests.
- Docs, comments and commit messages: concise, simplified technical English. Short sentences, one idea each.
- Comments explain why, not history. Do not refer to development increments or plans.
