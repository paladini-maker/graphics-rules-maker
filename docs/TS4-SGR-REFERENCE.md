# TS4 EA SGR reference

Source is the exact repository-root EA set from commit `fe73e9f3dbf31ae7a32400c08a296441d5b9bc12` (`latest EA`).

Blob SHA-1:
- GraphicsRules.sgr: `5a020006b4cdbc66ea491f4479f6c1e56388930a`
- GraphicsCards.sgr: `f778ded93f978df8f3e2cb1f7c290beb7b55e176`
- Ts4CommonRules.sgr: `1f56c7e05a492c76f49312489d5b96b2bd7828bd`

The three files remain immutable reference inputs. The application reads the installed copies at runtime and never replaces files in Game/Bin.

## Editor behavior

- The UI discovers `option` / `setting` blocks from the installed `GraphicsRules.sgr` and selected graphics/display options in `Ts4CommonRules.sgr`.
- A control with an unconditional top-level EA `setOption` value starts at that value.
- Options whose current value is selected by conditional hardware logic or external game settings start as **EA / game default (unchanged)**. That sentinel does not write an override.
- When a user selects a setting, the writer verifies that the option and setting token exist in the same EA option block, then appends a top-level `setOption <name> <setting>` directive after the existing script. Existing EA lines, comments, bytes and line endings are not normalized or rewritten.
- The writer only accepts simple option identifiers and setting tokens already declared by EA. Invalid or unknown choices are ignored.
- `GraphicsCards.sgr` is always read-only. It is not loaded through the legacy VideoCardDatabase parser and is never written to ConfigOverride.

## File deployment

The deployment target is `Documents/Electronic Arts/The Sims 4/ConfigOverride`. The writer stages:
- `GraphicsRules.sgr`
- `Ts4CommonRules.sgr`

The companion file is copied even when no common rules were changed because the main script includes it. Original Game/Bin files are never overwritten. Existing destination files receive `.bak` backups; if a later file commit fails, earlier committed outputs are rolled back from byte snapshots.

## Lexical inventory

The EA files contain option blocks beyond the subset exposed in the first UI pass. Options without discrete `setting` declarations (for example integer controls) are not exposed by the initial combo-box editor.

The counts are lexical inventory, not runtime or graphics-engine validation.
