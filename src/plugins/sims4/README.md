# The Sims 4 Game Writer

The TS4 writer is the only game plugin built by this fork.

## Current behavior

- Detects the installation root by looking for `Game/Bin/TS4_x64.exe` or `TS4_DX9_x64.exe`. It checks common EA App locations, Steam registry entries, each registered Steam library in `libraryfolders.vdf`, and registry install paths; manual folder selection remains available.
- Loads `GraphicsRules.sgr` and `Ts4CommonRules.sgr` from the selected installation's `Game/Bin`.
- Builds all 34 `GraphicsRules.sgr` options (30 discrete and four integer controls) plus six selected display/engine controls from `Ts4CommonRules.sgr`. Controls are grouped into Quality, Display, Rendering, Accessibility, Environment and extras, and Display and engine tabs. The `EA / game default (unchanged)` sentinel or a blank integer field emits no override.
- Discrete selectors show their numeric `Options.ini` value when an unambiguous literal `seti` declaration in the installed EA SGR files defines it. This includes the quality scale (`Low=1`, `Medium=2`, `High=3`, `VeryHigh=4`), `Off=0` / `On=1`, color-assist values, and the six `VisualQuality` presets (`Custom=0` through `Ultra=5`).
- Validates discrete tokens and numeric values against the matching EA option block type before appending `setOption` overrides.
- Deploys `GraphicsRules.sgr` and `Ts4CommonRules.sgr` to the existing Sims 4 user-data folder's `ConfigOverride`. It discovers localized folder names even before `Options.ini` exists. It ranks candidates using the `Config.log` Sims4 marker, `Options.ini` and existing `ConfigOverride`, then uses the most recently changed `Options.ini` to break ties. It falls back to `Documents/Electronic Arts/The Sims 4` only when no Sims 4 user-data folder exists.
- Declares the video-card database unsupported so the host does not parse, preview, back up or write `GraphicsCards.sgr`.
- Imports all graphics options whose numeric value maps uniquely to a declared setting token, plus supported integer fields and six curated common display/engine options. Missing, ambiguous, out-of-range, audio and gameplay values are left unchanged. VisualQuality preset overrides are written before individual quality overrides so the granular values take precedence.
- Provides JSON graphics profiles and up to 100 undo/redo steps for user edits.

## Safety boundaries

- No writes to `Game/Bin`.
- No parsing or rewriting of `GraphicsCards.sgr`.
- Existing EA SGR lines are retained byte-for-byte; selected overrides are appended.
- Destination backups and multi-file rollback are handled by the shared writer.
- Windows x64 Release compilation, CTest SGR regression tests against synthetic blocks and the exact root EA `GraphicsRules.sgr` / `Ts4CommonRules.sgr` fixtures, numeric Options.ini mappings, preset ordering, out-of-range rejection, portable staging and artifact upload are checked in CI. A live Sims 4 session has not yet validated ConfigOverride behavior. GPU-specific profile auto-selection and settings outside the graphics/display scope remain future work.
