Graphics Rules Maker — The Sims 4 Edition

This fork is dedicated to The Sims 4. The build compiles only the Sims4GameWriter plugin. Windows CI builds the x64 Release app, stages a portable directory, and publishes it as a short-lived workflow artifact.

The application auto-detects standard EA App/Steam installs, Steam registry locations and additional Steam libraries listed in `libraryfolders.vdf`; you can also select the installation folder manually. It reads these installed EA files from `Game/Bin`:
- GraphicsRules.sgr
- GraphicsCards.sgr (read-only; never parsed and rewritten by this application)
- Ts4CommonRules.sgr

The editor exposes all 34 GraphicsRules options in separate Quality, Display, Rendering, Accessibility and Environment / extras tabs, plus six display/engine controls from Ts4CommonRules.sgr. The selectors are generated from EA option/setting declarations. When the SGR scripts provide an unambiguous literal seti numeric constant, dropdowns also show the corresponding Options.ini number. The importer uses those declarations rather than guessing numeric enum order. The initial “EA / game default (unchanged)” choice leaves an option alone. When a value is selected, the writer validates the setting token against its EA option block and appends a setOption override after the existing script. It does not rewrite or normalize existing EA lines. VisualQuality presets are written before individual quality overrides so granular choices take precedence.

Deploy writes to the existing Sims 4 user-data folder's ConfigOverride directory. It discovers localized folder names (including a new profile before Options.ini exists), using the Config.log Sims4 marker, Options.ini presence and existing ConfigOverride as confidence signals. It falls back to Documents/Electronic Arts/The Sims 4 only if no Sims 4 user-data folder exists. GraphicsRules.sgr and its Ts4CommonRules.sgr companion are copied together. The original Game/Bin files are not overwritten. Existing ConfigOverride files are backed up before replacement; if one file in the set fails to commit, already-written files are rolled back.

Build requirements:
- CMake 3.24+
- C++17
- Qt 6.2+ (or Qt 5.15 using -DWITH_QT5=ON)
- ImageMagick 6 (`convert`) or ImageMagick 7 (`magick`) for Windows bundle/icon steps

The Windows x64 Release build, SGR regression suite and portable artifact pipeline pass in GitHub Actions. In-game validation of the ConfigOverride result is still required before release.
