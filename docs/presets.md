# Wave Rider — Presets

This is the contract for presets. The file format, the folder layout and the session keys below are saved by users and in sessions. Like parameter IDs, they never change after the first release; new things may only be added.

How it is built is in architecture.md, "Presets".

## What a preset holds

- **Every parameter except `bypass`**: 124 of the 125 in parameters.md. That includes `lookback` (a preset with negative inject offsets needs it), `inputGainDb`, `outputGainDb` and `mix` (the preset designer sets the level to make up for drive). There are no per-parameter locks.
- **Not** the `Editor` child (size, scope rate, freeze) or the `Randomiser` child (amount, ticked groups and slots). Those are the workspace, not the sound.
- **Metadata**: name, author, comment, the plugin version that wrote it, and the `stateVersion`.

There are no categories. The name carries the character of the sound. User presets can still be organised in subfolders (see "Where presets live").

## File format

One preset per file, extension **`.wrpreset`**, as readable UTF-8 XML so people can diff it, read it, and fix it by hand:

```xml
<?xml version="1.0" encoding="UTF-8"?>
<WaveRiderPreset presetVersion="1" stateVersion="2" pluginVersion="0.3.0"
                 name="Tidal Flange" author="Sgorpi" comment="Slow flange from a second slot in the past.">
  <p id="inputGainDb" v="0"/>
  <p id="preFilterHz" v="20000"/>
  <p id="lookback" v="0"/>
  ...
</WaveRiderPreset>
```

- The root tag is `WaveRiderPreset`. `presetVersion` is the version of this file format (starts at 1). `stateVersion` is the processor's `stateVersion`, and `pluginVersion` is `VERSION` from CMake.
- There is one `<p>` per parameter: `id` is the parameter ID, and `v` is the value in **real units** (what `getRawParameterValue` returns), not normalised 0–1. A range that grows later then still gives the same sound. A choice is stored as its index and a bool as 0 or 1. Values are written as the shortest decimal that gives the parameter the same value (`2`, not `1.9999999`), with a `.` whatever the locale.
- `comment` may be empty. Writing always produces all 124 `<p>` lines, in the order of `createParameterLayout()`.

### Loading rules

- If the root tag is not `WaveRiderPreset`, the file is not a preset: loading or importing it fails with a message, and nothing changes.
- **A missing ID** gets that parameter's default (an older preset loaded into a newer plugin).
- **An unknown ID is ignored** (a newer preset loaded into an older plugin). A higher `presetVersion` than the plugin knows is loaded the same way, as best effort.
- **An older `stateVersion`** (or none, which counts as 1) is migrated to the current meaning of the values, the same way as a session. See architecture.md, "State versions".
- A value outside the range is clamped (after the migration). A value that is not a finite number gets the default.
- `bypass` is never read, even if a hand-edited file contains it.

## Where presets live

### Factory presets

They are compiled into the plugin from `presets/factory/*.wrpreset` in the repo. They are read-only, can't be deleted, and are the same in every format. For a factory preset, the `name` attribute inside the file is its name. Changing one needs a new build.

### User presets

User presets live in **`<Documents>/Wave Rider/Presets/`**. `<Documents>` is the platform's documents folder: `~/Documents` on macOS and Linux, and the user's Documents on Windows.

- The folder is created the first time something is saved, imported, or Show preset folder is used.
- **For a user preset, the file name (without `.wrpreset`) is its name.** If someone renames the file in Finder or Explorer, the menu shows the new name. The `name` attribute is only used to name the file on Import.
- Subfolders are allowed, one level or more. They show as submenus, so users can make and fill them in their file browser. The plugin itself never creates subfolders.
- Every format and every host sees the same folder. Sharing means sending a file, and receiving means dropping it into the folder.
- The folder is rescanned each time the menu opens or ◀ ▶ is used, so new files appear without a restart.

### Settings file

**`<Documents>/Wave Rider/settings.xml`** holds settings shared by all formats and hosts. So far that is only `lastAuthor`, the author typed last in Save As.

### macOS AUv3

On macOS an AUv3 is always sandboxed. It gets a sandbox exception for `~/Documents/Wave Rider/`, so it reads and writes the same folder as the other formats. It also gets the "user-selected files" entitlement, for Import and Export through the system file chooser.

The plugin is distributed unsigned from GitHub (ad-hoc signature, no Developer ID). Whether macOS loads an ad-hoc-signed, sandboxed AUv3 with these entitlements must be checked on a Mac before release. If it does not, the AUv3 uses its own container, and only Import and Export move presets in or out. If the folder can't be opened at run time, the ⋯ menu says so ("Presets folder unavailable") and Show preset folder is disabled.

## What the session remembers

The sound of a session always comes from the parameters stored in the session, never from a preset file. A project therefore sounds the same even if the preset file was edited, renamed or deleted since.

Besides that, the session stores which preset was loaded, as a **`Preset` child** of the plugin state:

| Key | Value |
|-----|-------|
| `name` | display name of the loaded preset; empty for a state that never came from a preset |
| `source` | `factory` or `user` |
| `path` | user presets only: path relative to the user preset folder, with `/` separators, e.g. `Bass/Gnarly.wrpreset` |
| `modified` | `1` if the sound was changed after the preset was loaded or saved |

These keys are saved in sessions, so treat them like parameter IDs.

- A new instance starts on factory **Init**, unmodified.
- **Modified (`*`)**: any parameter change after a load or save sets it. That includes the editor, host automation, MIDI learn in the host, and Randomise. It is sticky: turning a knob back does not clear it. Only loading or saving clears it. The `*` survives saving and reopening the session.
- If the user preset named in the session no longer exists, the name still shows and **Save** acts as **Save As**.
- A state the host loads (session, or the host's own preset system) takes the name and flag from its `Preset` child. A state without one shows as "Init", modified.

## Host programs

`getNumPrograms()` is 1. Factory and user presets are not exposed as host programs, and there is no MIDI Program Change. The host's own preset save and load keeps working through `getStateInformation`. If host programs are added later, the factory list order is frozen at that point.

## Librarian controls

The controls are in a row at the top of the Global section. The knobs below shrink to make room.

```
[◀] [ Tidal Flange*                ▾ ] [▶] [Save] [⋯]
```

- **Name box**: shows the current preset's name, with `*` in the accent colour when modified. Clicking it opens the preset menu.
- **◀ ▶**: the previous and next preset (see "Order").
- **Save**: overwrites the current user preset without asking. On a factory preset, or a user preset whose file is gone, it opens Save As.
- **⋯**: the other actions.

### Preset menu (the name box)

One menu, not Factory/User submenus:

- A **Factory** heading, followed by the factory presets.
- A **User** heading, followed by the user presets at the top level and then one submenu per subfolder. With no user presets yet, it shows a greyed-out "No user presets yet".
- A tick on the current preset. Each item's comment, if it has one, is its tooltip.

### ⋯ menu

```
Save As…
Rename…            (user presets only)
Delete…            (user presets only)
─────────
Import…
Export…
Show preset folder
─────────
Init
```

### Behaviour

- **Save As…** opens an in-editor overlay across the whole editor, with a dimmed background, in the Ocean look:
  - **Name**: pre-filled with the current name.
  - **Author**: pre-filled with `lastAuthor`.
  - **Comment**: one or two lines.
  - **Folder**: "(top level)" or one of the existing user subfolders.

  The file name is the name made legal for file names (`File::createLegalFileName`). If that file exists, a confirm asks "'Name' exists. Replace?", with Replace and Cancel (back to the dialog). After saving, the current preset is the new one, unmodified, and `lastAuthor` is updated.
- **Rename…** uses the same overlay with only the Name field. It renames the file and updates the `name` attribute inside it, with the same Replace/Cancel confirm. Author and comment are only edited through Save As.
- **Delete…** asks "Delete 'Name'?" and then moves the file to the OS trash (`File::moveToTrash`). Where there is no trash, it falls back to a permanent delete. The sound stays loaded and the name keeps showing; Save then acts as Save As.
- **Import…** opens the system file chooser for one or more `.wrpreset` files and copies them into the top level of the user folder, named by their `name` attribute.
  - If that name is taken, the copy becomes "Name (2)", "Name (3)", and so on. Import never replaces a file.
  - Files that aren't valid presets are skipped.
  - A summary follows ("3 presets imported, 1 skipped").
  - Import does not load anything.
- **Export…** writes the current sound to a `.wrpreset` file wherever the user chooses, even if it's modified or a factory preset. It uses the current name, author and comment, or `lastAuthor` and an empty comment for a factory preset. It doesn't change the current preset or the `*`.
- **Show preset folder** opens the user preset folder in Finder, Explorer or the Linux file manager, creating it if needed.
- **Init** loads factory Init. It is the same as choosing Init in the menu.

Not yet (see roadmap.md): copy and paste a preset as text, dragging a file onto the editor, A/B compare, host programs.

## Order

◀ and ▶ walk one list that wraps around in both directions:

1. Factory: Init first, then the rest alphabetically.
2. User: top-level files alphabetically, then each subfolder alphabetically, with its files (and deeper subfolders) in the same order.

The same order is used in the menu.

- Sorting ignores case and is natural: "Flange 2" comes before "Flange 10".
- ▶ on the last preset goes to Init, and ◀ on Init goes to the last preset.
- If the current preset is not in the list (its file is gone, or the state never came from a preset), ▶ goes to Init and ◀ goes to the last preset.

## Loading

- **Loading never asks**, even over a modified sound. Unsaved changes are lost, which is normal while auditioning.
- **The dip.** A load from the editor (menu, ◀ ▶, Init) silences the output briefly instead of gliding every parameter to its new value:
  1. The output fades to silence on the old settings.
  2. The new values are applied with no smoothing.
  3. The output fades back in once the new sound has formed.

  Each fade is 10 ms, set by one constant (architecture.md, "Presets"). For most presets the gap is about 20 ms. A preset with a long window, Lookback or inject offset stays silent longer, until its fit and inject delays are filled: a slot's values are right once the fit holds a full window, and its inject delay then has to fill. At the extremes (50 ms window, 20 ms Lookback, 50 ms inject offset) that is about 120 ms. That way nothing of the old sound and no half-filled fit is heard.
- If the audio isn't running, the values are applied directly after a short timeout, so a load never hangs.
- While **bypassed**, a load applies directly, without the dip, because the bypassed output doesn't depend on the preset.
- A preset with a different `lookback` changes the reported latency. Some hosts briefly glitch while they re-compensate. The dip hides most of it.
- **Randomiser**:
  - Loading a preset clears the Randomise undo.
  - Randomise and Undo themselves keep using normal smoothing, not the dip, because they edit the current sound.
  - Randomise sets `*`.

## Factory set

33 presets in one flat list: Init first, then the rest alphabetically (see "Order"). Each was tuned and signed off by ear. The files in `presets/factory/` are the truth; this table only lists them.

| Name | Author | Comment |
|------|--------|---------|
| Init | Sgorpi | Start here. Defaults, near-transparent. |
| 303 chorus crackle | Tex-nd | subtle chorus and crackle |
| 909 kick breather | Tex-nd | 909 kick breathing in your neck |
| 909 kick style | Tex-nd | aggressive distortion |
| 909 tail | Tex-nd | Brings out a tail and a transient |
| 909 tail static | Tex-nd | Brings out a tail and a transient |
| Brine Clip | Sgorpi | Thick and loud. |
| Chorus Tide | Sgorpi | Chorus. |
| Click Harvest | Sgorpi | Transient grit. |
| Comb Breaker | Sgorpi | Stepping combs. |
| Crushed Shell | Sgorpi | Lo-fi. |
| Doppler Pass | Sgorpi | A source passing by, back and forth. |
| Fart in a can | Sgorpi | brrrlmpp |
| Fold Tide | Sgorpi | Moving foldback. |
| Formant Drift | Sgorpi | Vowel-like drift. |
| Future Splatter | Sgorpi | Predictive distortion that follows how fast the input moves. |
| Kick crusher | Tex-nd | crushing your kick |
| Kick italo | Tex-nd | Input a moderately distorted kick and turn the filter and degree knobs |
| Kick jumpy | Tex-nd | Got some bounce |
| Kick rider | Tex-nd | Put in a distorted kick |
| Nervous Note | Tex-nd | Note following Vibrato weirdness |
| Note Comb | Sgorpi | Play a MIDI note: a comb tuned to it (notes above about 50 Hz). |
| Note overtone | Sgorpi | Residual of a fit evaluated at a fraction of a note-position |
| Note Seer | Sgorpi | Play MIDI notes: the prediction follows the pitch. |
| Plucker | Sgorpi | Plucks |
| Presence Push | Sgorpi | Subtle edge and air. |
| Residue | Sgorpi | Clicks, noise and transients only. |
| Seasick | Sgorpi | Wide vibrato. |
| Soft Focus | Sgorpi | Rounds the edges off without delay against the dry. |
| Spray Ahead | Sgorpi | Bright, unstable splatter. |
| Swell Seer | Sgorpi | Play MIDI notes: each note splashes, then settles. |
| Tidal Flange | Sgorpi | Slow flange shaped by the waveform. |
| Warm Blur | Sgorpi | Dark and thick. |

To change a factory preset, save the tuned sound as a user preset with the right author and copy it over the file. See development.md, "Changing a factory preset".

