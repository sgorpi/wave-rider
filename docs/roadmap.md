# Wave Rider — Roadmap

Planned and deferred work. Nothing here is promised by a date.

## Next

- **Mac release check** on real hardware: the installer, VST3, AU, CLAP, Standalone, the shared preset folder, and the mouse, trackpad and keys on knobs (development.md, "Mac release check"). The mouse and keys on Windows too.
- **AUv3**: build the macOS job with the Xcode generator, so JUCE embeds the app extension in the Standalone and signs it with the sandbox entitlements (architecture.md, "macOS sandbox (AUv3)"). Then run the AUv3 part of the Mac check.
- **Signed builds**: Developer ID signing and notarization on macOS, Azure Trusted Signing on Windows. CI already has the steps; they run once the secrets exist (development.md, "Secrets").
- **Linux packages**: `.deb` and `.rpm` next to the tarball.

## Later

- **A second polynomial fit**, so slots can read fits with a different degree and window. The engine leaves room for it. Reserved IDs: `slotNFit`, `poly2Degree`, `poly2WindowMs`.
- **Feedback**: feeding a slot's value back into the fit. Reserved ID: `slotNFeedback`.
- **Polyphonic note tracking**. Note mode now follows one note (last-note priority).
- **Oversampling** of the shapers, the mix and the hard clip. The design is decided (architecture.md, "Oversampling (deferred)"). Measure the shapers' alias levels first. Reserved ID: `oversampling` (Off / 2× / 4×, default Off, not automatable).
- **The trigonometric sliding window** from FFAL (`TrigonometricPolynomialSlidingWindow`, in `tests/reference/ffal/`): a Fourier fit instead of a polynomial one.
- **Presets**: copy and paste a preset as text, dropping a file onto the editor, A/B compare, host programs.

The reserved IDs are part of the parameter contract: see [parameters.md](parameters.md), "Reserved for later".
