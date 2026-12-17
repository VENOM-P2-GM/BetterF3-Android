# Changelog

All notable changes to BetterF3 will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [0.1.0] - 2026-12-17

### Added

- Ported the BetterF3 HUD from [BetterTools PR #23](https://github.com/VENOM-P2-GM/BetterTools/pull/23).
- Added a standalone LeviLauncher native mod with its own ARM64 game hooks and EGL frame hook.
- Added a standalone JSON configuration at the mod's `config/config.json` path.
- Added movable left and right HUD columns, optional section groups, classic/custom colors, background styling, animation, and HUD editor snapping.
- Added Bedrock-native coordinates, chunk data, rotation, dimension, speed, world time, weather, lighting, terrain, nearby entity, target, system, and graphics telemetry.
- Added lip metadata, `.mcmod` packaging, and a tag-driven GitHub release workflow.

### Notes

- The first release targets 64-bit ARM Android devices and the Minecraft/LeviLauncher runtime supported by the included signatures.
- Values unavailable through Bedrock's native client APIs are displayed as unavailable rather than inferred from Java-only data.
