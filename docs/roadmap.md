# Wave Rider — Roadmap

Planned and deferred work. Nothing here is promised by a date.

## 0.2.0

- **Mac release check** on real hardware: the installer, VST3, AU, CLAP, Standalone and the shared preset folder (development.md, "Mac release check").
- **AUv3**: build the macOS job with the Xcode generator, so JUCE embeds the app extension in the Standalone and signs it with the sandbox entitlements (architecture.md, "macOS sandbox (AUv3)"). Then run the AUv3 part of the Mac check.
- **Signed builds**: Developer ID signing and notarization on macOS, Azure Trusted Signing on Windows. CI already has the steps; they run once the secrets exist (development.md, "Secrets").
- **Linux packages**: `.deb` and `.rpm` next to the tarball.
- **Sound and control changes** from user testing:
  - LFO divisions sorted by length.
  - Half the slot position range, and Tame: an optional per-slot cut for positions far outside the window.
  - Peak Cut: a cut at the fit's resonance peak.
  - A gentler Foldback.
  - A second envelope, and curved envelope segments.
  Saved sessions and presets are migrated.
- **Editor**: a more compact layout, the randomiser options in a call-out, and a scope that shows what the settings do.

## Later

- **A second polynomial fit**, so slots can read fits with a different degree and window. The engine leaves room for it. Reserved IDs: `slotNFit`, `poly2Degree`, `poly2WindowMs`.
- **Feedback**: feeding a slot's value back into the fit. Reserved ID: `slotNFeedback`.
- **Polyphonic note tracking**. Note mode now follows one note (last-note priority).
- **Oversampling** of the shapers, the mix and the hard clip. The design is decided (architecture.md, "Oversampling (deferred)"). Measure the shapers' alias levels first. Reserved ID: `oversampling` (Off / 2× / 4×, default Off, not automatable).
- **The trigonometric sliding window** from FFAL (`TrigonometricPolynomialSlidingWindow`, in `tests/reference/ffal/`): a Fourier fit instead of a polynomial one.
- **Presets**: copy and paste a preset as text, dropping a file onto the editor, A/B compare, host programs.

The reserved IDs are part of the parameter contract: see [parameters.md](parameters.md), "Reserved for later".
