# Changelog

All notable changes to BetterF3 are documented here.

## [0.4.2] - 2026-12-19

### Fixed

- Pie chart timing is now opt-in: the `ClientInstanceUpdateEvent` subscriber, the per-update timer, and the `LevelRenderer::renderLevel` timer are only attached while **Pie Chart** is enabled, so a pie-off build has the same hook workload as 0.3.0.
- World telemetry is gated on the first `LevelRenderer::renderLevel` pass (a world actually being rendered) instead of the first player tick, so no world-object reads run while Bedrock is still constructing the world.
- Removed the mutex lock from the `ClientInstance::update` hook path (lock-free accumulator; no mutex work in the game tick hook).

### Added

- **Safe Mode (disable telemetry hooks)** toggle that disables every world/HUD hook while keeping the settings menu.
- Diagnostic logging to logcat (tag `BetterF3`) and `betterf3.log` in the mod config folder: signature resolution count, hook install results, module init, first render pass, first player tick, and first HUD frame.

## [0.4.1] - 2026-12-19

### Fixed

- Restored the world-loading safety work from v0.1.1 that the 0.2.0 BetterTools rebase dropped:
  - Every world-object read (`Actor`, `Player`, `Level`, `Dimension`, `BlockSource`, `HitResult`, `Weather`) is backed by the `safeReadField`/`safeReadMemory` reader, so an unmapped or half-constructed object returns a fallback instead of faulting while Bedrock constructs a player or world.
  - World telemetry now waits for valid `level` and `dimension` objects before dereferencing the player, and the unsafe `ClientInstance::region()` fallback is removed.
  - Player-tick telemetry is throttled to one sample per 50 ms to reduce work in the game tick hook during the loading screen.
- Host regression tests in `tests/sdk_safe_read_test.cpp` cover unreadable world objects and valid world-object reads.

## [0.4.0] - 2026-12-19

### Added

- Optional frame-time **Pie Chart** HUD widget (off by default) with its own **Pie Chart** category in the mod menu (enable it in the BetterF3 settings, no F3+1 key combination required).
- Pie slices show the share of the frame interval spent in each section BetterF3 can measure: **Tick** (`ClientInstance::update`), **Render** (`LevelRenderer::renderLevel`), **HUD** (BetterF3 frame build), and the unmeasured **Other / Wait** remainder of the frame.
- Configurable chart diameter, exponential smoothing (0 to 0.95), legend on/off, unmeasured remainder on/off, chart background, solid pie vs. ring layout, and per-section slice colors.
- The chart is draggable in the LeviLauncher HUD Editor as its own **BetterF3 Pie Chart** element and its position is saved as `hudPiePosX` / `hudPiePosY` in the BetterF3 config.
- Deterministic host test `tests/betterf3_pie_test.cpp` covering frame accumulation, slice percentages and triangle tessellation.

### Changed

- `ClientInstanceUpdateEvent` now carries how long the original update call took, and the world-render pass records how long `LevelRenderer::renderLevel` runs, feeding the pie chart with real per-frame timings.

## [0.3.0] - 2026-12-18

### Added

- Optional chunk-border outlines around the player while the F3 HUD is open, with a settings toggle.

### Changed

- Replaced the BetterF3 package icon with the updated artwork from Google Drive.

## [0.2.0-test.1] - 2026-12-17

### Testing

- Experimental ARM64 package rebuilt from the standalone BetterTools PR #23 runtime.
- This prerelease is intended for Android 16 and Minecraft Bedrock Native world-loading verification.
- Do not keep an older BetterTools package enabled alongside this build.

## [0.2.0] - 2026-12-17

### Changed

- Rebased the standalone package on the original BetterTools runtime, event bus, game hooks, launcher bridge, SDK, and configuration structure.
- Reduced the module registry to BetterF3 only; ArmorHUD, Crosshair, Inventory HUD, visual modules, player modules, and utility modules are not compiled or registered.
- Kept BetterF3 PR #23's tested module implementation and BetterTools-style HUD rendering path.
- Renamed the package/library identity to BetterF3 while retaining the copied runtime namespace internally for compatibility with the original source.

### Fixed

- Removed the custom standalone lifecycle and telemetry path that could leave Bedrock on the world-loading screen.
- Avoided loading unrelated modules and their hooks alongside BetterF3.

## [0.1.1] - 2026-12-17

### Fixed

- Added safe world-telemetry reads and deferred native access during world loading.

## [0.1.0] - 2026-12-17

### Added

- Initial standalone BetterF3 Android package, ARM64 build metadata, `.mcmod` packaging, lip metadata, and release workflow.
