# TS4 EA SGR reference

Source is the exact repository-root EA set from commit `fe73e9f3dbf31ae7a32400c08a296441d5b9bc12` (`latest EA`).

Blob SHA-1:
- GraphicsRules.sgr: `5a020006b4cdbc66ea491f4479f6c1e56388930a`
- GraphicsCards.sgr: `f778ded93f978df8f3e2cb1f7c290beb7b55e176`
- Ts4CommonRules.sgr: `1f56c7e05a492c76f49312489d5b96b2bd7828bd`

The three files remain immutable reference inputs. The application reads the installed copies at runtime and never replaces files in Game/Bin.

## Editor behavior

- The UI discovers `option` / `setting` blocks from the installed `GraphicsRules.sgr` and selected graphics/display options in `Ts4CommonRules.sgr`. It shows all 34 GraphicsRules options, organized into Quality, Display, Rendering, Accessibility, and Environment / extras, plus six display/engine options from the common file.
- A control with an unconditional top-level EA `setOption` value starts at that value.
- Options whose current value is selected by conditional hardware logic or external game settings start as **EA / game default (unchanged)**. That sentinel does not write an override.
- When a user selects a setting, the writer verifies that the option and setting token exist in the same EA option block, then appends a top-level `setOption <name> <setting>` directive after the existing script. Existing EA lines, comments, bytes and line endings are not normalized or rewritten.
- The writer only accepts simple option identifiers and setting tokens already declared by EA. Invalid or unknown choices are ignored.
- Quality presets and individual properties are independently editable. When both `VisualQuality` and individual quality controls are overridden, the preset is emitted first, followed by the granular overrides, so the individual selections win.
- The **Quality profiles** editor exposes all six `VisualQuality` profiles (`Custom`, `Low`, `Low-Medium`, `Medium`, `High`, and `Ultra`) as separate tabs. Each tab includes all 12 settings used by EA profile mappings: `SceneResolution`, `SimQuality`, `ObjectQuality`, `LightingQuality`, `GeneralReflections`, `EdgeSmoothing`, `VisualEffects`, `ViewDistance`, `PostProcessing`, `AdvancedRendering`, `TerrainSlopeScaling`, and `UseUncompressedTextures`.
- Profile settings default to **EA profile default**. Choosing a value stores a profile-specific override, which is appended inside that profile only; it does not alter the same setting in other profiles. `Custom` exposes the same 12 controls even though EA ships it without profile assignments.
- EA `High` and `Ultra` profiles contain VRAM-dependent choices. Those branches and their conditions are parsed and shown in the control tooltip; they remain unchanged unless the user selects an explicit override. `TerrainSlopeScaling` is declared in `Ts4CommonRules.sgr` but referenced by the main profile block, so profile validation reads both EA scripts.
- Each profile tab also expands every quality `optionProp` into the complete set of reachable `prop` assignments. The property catalog includes all setting tokens available for the twelve quality options, not only the current preset choice, so a property override remains available when the user changes a selector. Rows identify the source option/setting, EA property name and original value.
- All nested `if` / `elseif` / `else` branches are retained as boolean activation paths. The table exposes both the profile-level condition (for example VRAM selection) and the property-level condition (for example `isLiveEdit`, VRAM or RAM cache sizing). Each assignment/condition variant has its own profile-local text override. Blank values leave the EA branch untouched; a nonblank value is appended inside the matching `VisualQuality` setting under the same condition. Values are single-line literals only; line breaks and comment injection are rejected.
- The `Custom` profile has no built-in `optionProp` mapping in EA. Its property table therefore shows the union of all property branches available through the twelve quality options; a property override is applied when its corresponding option setting is selected for Custom.
- `GraphicsCards.sgr` is always read-only. It is not loaded through the legacy VideoCardDatabase parser and is never written to ConfigOverride.

## File deployment

The deployment target is `<Sims 4 user-data folder>/ConfigOverride`. The writer discovers the localized user-data directory, even before `Options.ini` exists. It ranks candidates using the Sims4 marker in `Config.log`, `Options.ini` presence and an existing `ConfigOverride`, then uses the newest `Options.ini` to break ties. It falls back to `Documents/Electronic Arts/The Sims 4` only when no Sims 4 user-data directory exists. The writer stages:
- `GraphicsRules.sgr`
- `Ts4CommonRules.sgr`

The companion file is copied even when no common rules were changed because the main script includes it. Original Game/Bin files are never overwritten. Existing destination files receive `.bak` backups; if a later file commit fails, earlier committed outputs are rolled back from byte snapshots.

## Lexical inventory

The editor exposes the 30 discrete graphics options, four integer controls from `GraphicsRules.sgr` (`UiScale`, `ResolutionWidth`, `ResolutionHeight`, `ResolutionRefresh`), and the integer `FrameRateLimit` plus five display/engine selectors from `Ts4CommonRules.sgr`. Integer fields are written only when the user changes their value; blank fields preserve EA's current/default and conditional logic. Other `Ts4CommonRules.sgr` options include audio, gameplay, telemetry, online, and pack-specific settings and are intentionally excluded from this graphics-focused editor.

### Options.ini numeric mapping

The importer derives mappings from literal seti declarations in the installed EA SGR files and the matching setting token in each option block. It does not infer an enum from position or from another setting.

Verified shared constants in this EA SGR set include:
- Off=0, On=1
- Low=1, Medium=2, High=3, VeryHigh=4
- VisualQualityCustom=0, VisualQualityLow=1, VisualQualityLowMedium=2, VisualQualityMedium=3, VisualQualityHigh=4, visualQualityUltra=5
- Color-assist names are mapped through their own literal seti constants.

Thus a numeric value is imported only when exactly one token in that option block matches it. Conflicting duplicate seti constants, missing mappings, unrecognized option names, and values outside the supported integer range are skipped. The importer covers all graphics options in GraphicsRules.sgr, supported integer settings, and six curated display/engine options in Ts4CommonRules.sgr; audio and gameplay-only common options are excluded. ResolutionRefresh=4294967295 is treated as an unsupported unsigned sentinel and left unchanged.

User edits provide up to 100 undo/redo steps, and profiles are stored as versioned JSON. Integer values are constrained to non-negative 32-bit values in the current UI; the writer independently rejects values that do not match an EA integer option declaration. The counts are lexical inventory, not runtime or graphics-engine validation.
