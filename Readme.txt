Graphics Rules Maker — The Sims 4 Edition

This fork is dedicated to The Sims 4. The build compiles only the Sims4GameWriter plugin.

The application reads the installed EA files from Game/Bin:
- GraphicsRules.sgr
- GraphicsCards.sgr (read-only; never parsed and rewritten by this application)
- Ts4CommonRules.sgr

The editor exposes only options with real EA option/setting blocks and top-level setOption defaults. It patches the exact setOption directive while preserving comments, ordering and CRLF/LF line endings.

Deploy writes to Documents/Electronic Arts/The Sims 4/ConfigOverride. GraphicsRules.sgr and its Ts4CommonRules.sgr companion are copied together. The original Game/Bin files are not overwritten.

Build requirements:
- CMake 3.24+
- C++17
- Qt 6.2+ (or Qt 5.15 using -DWITH_QT5=ON)
- ImageMagick for the existing Windows bundle/icon steps

This is an early TS4-only development fork. Validate output against the exact installed EA patch before using it in a live game.
