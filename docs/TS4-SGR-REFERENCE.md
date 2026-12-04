# TS4 EA SGR reference

Source is the exact repository-root EA set from commit `fe73e9f3dbf31ae7a32400c08a296441d5b9bc12` (`latest EA`).

Blob SHA-1:
- GraphicsRules.sgr: `5a020006b4cdbc66ea491f4479f6c1e56388930a`
- GraphicsCards.sgr: `f778ded93f978df8f3e2cb1f7c290beb7b55e176`
- Ts4CommonRules.sgr: `1f56c7e05a492c76f49312489d5b96b2bd7828bd`

Lexical inventory (not runtime validation):

| File | option blocks | unique ConfigGroup props | setOption statements |
|---|---:|---:|---:|
| GraphicsRules.sgr | 34 | 93 | 54 |
| Ts4CommonRules.sgr | 105 | 122 | 97 |

## GraphicsRules.sgr options
- `LightingQuality`
- `GeneralReflections`
- `ObjectQuality`
- `VisualEffects`
- `PostProcessing`
- `UseUncompressedTextures`
- `TerrainQuality`
- `EdgeSmoothing`
- `SimQuality`
- `ViewDistance`
- `AdvancedRendering`
- `UseHiDpi`
- `UiScale`
- `UseOSDpi`
- `ResolutionWidth`
- `ResolutionHeight`
- `ResolutionRefresh`
- `SceneResolution`
- `VisualQuality`
- `FullScreen`
- `ThunderSnowStorms`
- `IcyConditions`
- `DynamicKeyboardLightingEnabled`
- `RazerOptionEnabled`
- `NPCCivicVoting`
- `EcoFootprintGameplay`
- `BuildEcoEffects`
- `LifestylesEffects`
- `DustSystem`
- `CreatureAging`
- `StoryProgressionEffects`
- `ColorAssistType`
- `ColorAssistContrast`
- `ColorAssistBrightness`

## Ts4CommonRules.sgr options
- `NumBoots`
- `TerrainSlopeScaling`
- `ForceDX9`
- `VerticalSync`
- `WindowedFullScreen`
- `FrameRateLimit`
- `DisableScreensaverInFullscreenMode`
- `AudioQuality`
- `AudioOutputMode`
- `MasterLevel`
- `VoiceLevel`
- `SoundFXLevel`
- `MusicLevel`
- `MenuMusicLevel`
- `UISoundSXLevel`
- `AmbientLevel`
- `FocusMute`
- `MoodChange`
- `VoiceMute`
- `SoundFXMute`
- `MusicMute`
- `UIMute`
- `AmbientMute`
- `MatchSpeedStereoMusic`
- `SafeForStreamMusic`
- `EdgeScrolling`
- `EdgeScrollingWarning`
- `EnableTelemetry`
- `InvertHorizontalRotation`
- `InvertVerticalRotation`
- `AdvancedCamera`
- `FPInvertHorizontalRotation`
- `FPInvertVerticalRotation`
- `FPDisableCameraBob`
- `CameraSpeed`
- `FPCameraSpeed`
- `CursorSpeed`
- `CursorAcceleration`
- `CursorScale`
- `ScreenshotPostUI`
- `VideoCaptureSize`
- `VideoCaptureQuality`
- `VideoCaptureSound`
- `VideoCaptureTime`
- `VideoCaptureHideUI`
- `AutonomyHousehold`
- `AutonomyDisabledForActiveSim`
- `SimsSetAgeSpeed`
- `SimsSetAgingEnabled`
- `TradSocialMenuEnabled`
- `MemoriesHelperEnabled`
- `AutoAgeUnplayed`
- `NPCReplacement`
- `DeathInventoryHandling`
- `TutorialEnabled`
- `ShowPCCheatSheet`
- `MaxProtectedSims`
- `SeasonLength`
- `RainOptions`
- `SnowOptions`
- `TemperatureEffects`
- `LunarCycleLength`
- `LunarPhaseLock`
- `DisableLunarEffects`
- `FameStartSimsOptedOut`
- `Acne`
- `WhimSystem`
- `SelfDiscovery`
- `CareerLayOff`
- `ShowModListStartup`
- `ModsDisabled`
- `ScriptModsEnabled`
- `ShowOnlineNotifications`
- `AutoReconnect`
- `OnlineAccess`
- `DisableComments`
- `AnimaticPack`
- `SurveysEnabled`
- `MuteTutorialNarration`
- `EnableFTUETutorialStart`
- `GuidanceAutoEnabled`
- `GuidanceEnabled`
- `PackGuidanceEnabled`
- `GuidancePack`
- `AutomaticDownloads`
- `CDSPollFrequency`
- `CDSAutomaticUpdatesUnderAge`
- `RestrictNPCWerewolves`
- `RestrictNPCFairies`
- `BalanceSystemEnabled`
- `LuckEnabled`
- `AilmentsEnabled`
- `PivotalMomentsEnabled`
- `MultiUnitEventsEnable`
- `MultiUnitHiddenByDefault`
- `MatchmakingGallerySimsEnable`
- `MatchmakingGallerySimsFavoritesOnlyEnable`
- `MatchmakingOccultSimsEnable`
- `SmallBusinessEventsEnable`
- `NPCBlackmailSystemEnabled`
- `ScandalSystemEnabled`
- `NPCAutonomyFriendly`
- `NPCAutonomyRomantic`
- `NPCAutonomyBreakups`
- `FeaturePreviewBuild`

## Safety and parser requirements
- Preserve original EA SGR as immutable reference inputs.
- Apply source-span patches only; preserve line endings, comments, ordering and unknown directives.
- Understand nested conditional and option blocks, include/sinclude, prop/setProp/setOption, seti/setb.
- Only expose UI controls for real EA option blocks, mapping each selection to its exact prop assignments.
- Keep GraphicsCards.sgr byte-identical in v1.
- Never claim arbitrary engine properties are safe user-facing toggles.
- Do not overwrite Game/Bin; use backed-up ConfigOverride deployment and rollback.
- Existing GameWriterInterface assumes one rules file plus one video-card database; TS4 requires a three-file/include-aware transaction. The legacy interface must be adapted before a real writer can be shipped.
