# The Sims 4 Game Writer

The TS4 writer is the only game plugin built by this fork.

## Current behavior

- Detects the installation root by looking for `Game/Bin/TS4_x64.exe` or `TS4_DX9_x64.exe`. It checks common EA App locations, Steam registry entries, each registered Steam library in `libraryfolders.vdf`, and registry install paths; manual folder selection remains available.
- Loads `GraphicsRules.sgr` and `Ts4CommonRules.sgr` from the selected installation's `Game/Bin`.
- Builds 30 discrete graphics selectors and numeric controls for `UiScale`, `ResolutionWidth`, `ResolutionHeight`, `ResolutionRefresh`, and `FrameRateLimit` from installed EA `option` / `setting` / `integer` declarations. The `EA / game default (unchanged)` sentinel or a blank integer field emits no override.
- Validates discrete tokens and numeric values against the matching EA option block type before appending `setOption` overrides.
- Deploys `GraphicsRules.sgr` and `Ts4CommonRules.sgr` to the user's `ConfigOverride` folder.
- Declares the video-card database unsupported so the host does not parse, preview, back up or write `GraphicsCards.sgr`.

## Safety boundaries

- No writes to `Game/Bin`.
- No parsing or rewriting of `GraphicsCards.sgr`.
- Existing EA SGR lines are retained byte-for-byte; selected overrides are appended.
- Destination backups and multi-file rollback are handled by the shared writer.
- Windows x64 Release compilation succeeded in GitHub Actions. The staging and artifact-upload steps are being verified separately. A live Sims 4 session has not yet validated ConfigOverride behavior. Profile presets, current user `Options.ini` value import, undo/history UI and GPU-specific profiles remain future work.
