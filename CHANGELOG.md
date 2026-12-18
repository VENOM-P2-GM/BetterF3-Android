# Changelog

All notable changes to BetterF3 are documented here.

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
