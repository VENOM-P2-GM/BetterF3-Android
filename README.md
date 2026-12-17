# BetterF3

BetterF3 is a standalone native HUD mod for Minecraft Bedrock on Android. It is packaged for [LeviLauncher](https://github.com/LiteLDev/LeviLaunchroid) and distributed as a [`lip`](https://github.com/LiteLDev/lip) package from this repository.

This project ports the BetterF3 HUD from [VENOM-P2-GM/BetterTools PR #23](https://github.com/VENOM-P2-GM/BetterTools/pull/23). Unlike the original module, this repository is intentionally self-contained: it has its own game signatures and hooks, HUD lifecycle, JSON configuration, package manifest, and release artifact. It does not load or depend on BetterTools.

## Installation

### With lip

```sh
lip install github.com/VENOM-P2-GM/BetterF3-Android
```

The package can also be found through LeviLauncher's Resource Hub when the repository is indexed.

### Manually

1. Install [LeviLauncher](https://github.com/LiteLDev/LeviLaunchroid) on an Android 9 or newer device.
2. Download `BetterF3.mcmod` from the [latest release](https://github.com/VENOM-P2-GM/BetterF3-Android/releases/latest).
3. Import the `.mcmod` file through LeviLauncher's mod manager and enable BetterF3.
4. Start Minecraft through LeviLauncher.

## Features

BetterF3 renders a compact, color-coded F3-style overlay with independently movable columns.

- Bedrock version, FPS, frame time, game tick time, and TPS
- Precise, block, chunk-relative, and chunk coordinates
- Cardinal direction, yaw, pitch, dimension, and movement speed
- World day/time, weather, combined brightness, and highest solid block
- Nearby entity totals with player/mob breakdown
- Crosshair block/entity details, face, light emission, and distance
- Android/Linux OS, memory, process RSS, CPU, display, GPU, and graphics API details
- Optional line backgrounds, text shadows, animated show/hide transitions, classic colors, and custom colors
- HUD editor elements for both columns with grid, element, and center snapping
- Android key code 133 (F3) and an optional LeviLauncher F3 overlay button

Telemetry is throttled and guarded. Unreadable native memory and client values are treated as unavailable rather than dereferenced or invented.

## Configuration

The mod writes its own JSON file at the path supplied by LeviLauncher:

```text
<BetterF3 mod directory>/config/config.json
```

The root object contains the HUD settings directly; there is no BetterTools `Modules` wrapper. A new configuration is created with safe defaults. Most values can be changed from LeviLauncher's BetterF3 configuration screen, while `hudPosX`, `hudPosY`, `hudPosRightX`, and `hudPosRightY` are maintained by the HUD editor.

## Building

Requirements:

- xmake
- Android NDK r28c
- Python 3

Build the release library and `.mcmod` package for ARM64:

```sh
xmake f -y -p android -a arm64-v8a -m release \
  --ndk=/path/to/android-ndk-r28c \
  --ndk_sdkver=28 --ndk_stdcxx=c++_shared
xmake -r -y
```

The build produces:

```text
build/android/arm64-v8a/release/libBetterF3.so
build/android/arm64-v8a/release/BetterF3.mcmod
```

The package contains `manifest.json`, `libBetterF3.so`, `icon.png`, and the Minecraft font resource used by the overlay. The packaging script validates every archive entry and parses metadata from [`include/betterf3/Version.hpp`](include/betterf3/Version.hpp).

## Releases and lip metadata

The package id and release version live in [`lip.toml`](lip.toml). Releases are made from matching tags. For version `0.1.0`:

```sh
git tag v0.1.0
git push origin v0.1.0
```

The [release workflow](.github/workflows/release.yml) checks that the tag matches `lip.toml`, builds with NDK r28c, creates `BetterF3.mcmod`, and attaches it to the GitHub release. The resulting URL is the one used by lip:

```text
https://github.com/VENOM-P2-GM/BetterF3-Android/releases/download/v0.1.0/BetterF3.mcmod
```

## Compatibility and safety

- `arm64-v8a` Android devices only
- Android 9 or newer is recommended
- The native signatures in this release are tied to the Bedrock runtime family used by the source project; a game update may require refreshed signatures
- BetterF3 only observes native game state and draws HUD commands; it does not change reach, collisions, packets, or game rules

Do not use LeviLauncher or BetterF3 to violate Mojang or Microsoft's user agreements. The authors are not responsible for bans, data loss, or other issues caused by use of this software.

## Credits and license

The BetterF3 HUD implementation is ported from [BetterTools PR #23](https://github.com/VENOM-P2-GM/BetterTools/pull/23), with the standalone lifecycle, hooks, configuration, and packaging provided here. The source is released under the MIT License; see [`LICENSE`](LICENSE).
