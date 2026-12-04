# The Sims 4 Game Writer

The TS4 writer is the only game plugin built by this fork.

## Current behavior

- Detects the installation root by looking for `Game/Bin/TS4_x64.exe` or `TS4_DX9_x64.exe`, with common EA App and Steam locations plus registry hints.
- Loads `GraphicsRules.sgr` and `Ts4CommonRules.sgr` from the selected installation's `Game/Bin`.
- Builds selectors from actual EA `option` / `setting` declarations. The initial `EA / game default (unchanged)` option means no override is emitted.
- Validates user-selected option names and tokens against the matching EA option block before appending `setOption` overrides.
- Deploys `GraphicsRules.sgr` and `Ts4CommonRules.sgr` to the user's `ConfigOverride` folder.
- Declares the video-card database unsupported so the host does not parse, preview, back up or write `GraphicsCards.sgr`.

## Safety boundaries

- No writes to `Game/Bin`.
- No parsing or rewriting of `GraphicsCards.sgr`.
- Existing EA SGR lines are retained byte-for-byte; selected overrides are appended.
- Destination backups and multi-file rollback are handled by the shared writer.
- This is not yet compiled or validated in a live Sims 4 session. Integer options, profile presets, current user Options.ini values and GPU-specific profiles are future work.
