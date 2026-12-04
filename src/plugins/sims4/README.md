# The Sims 4 writer integration

This is the TS4-only integration boundary. The repository-root EA files are authoritative reference data and remain unmodified.

The legacy host interface models a single rules file and a video-card database. TS4 uses GraphicsRules.sgr, GraphicsCards.sgr and Ts4CommonRules.sgr with include relationships, so a correct writer requires a multi-file transaction API and source-span patching. Do not fake this using the old two-file writer.

Implementation requirements:
1. Build a TS4-specific settings widget from actual EA option/setting blocks.
2. Keep unknown directives and formatting intact.
3. Resolve include/sinclude safely relative to Game/Bin.
4. Keep GraphicsCards.sgr read-only initially.
5. Deploy through ConfigOverride with backup, verification and rollback.
6. Verify current installed SGR hashes before enabling write operations.

This directory is an integration scaffold, not a completed writer plugin.
