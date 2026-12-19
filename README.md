# BetterF3

BetterF3 is a native ARM64 HUD mod for Minecraft Bedrock on Android. It is built from the working BetterTools runtime and SDK structure, with the module registry reduced to **BetterF3 only**. It is packaged for LeviLauncher as `BetterF3.mcmod`.

The BetterF3 HUD implementation comes from [BetterTools PR #23](https://github.com/VENOM-P2-GM/BetterTools/pull/23). This repository contains the copied runtime, hooks, event bus, launcher bridge, SDK, and configuration code needed to run that module; it does not load BetterTools or any other module.

## Installation

### With lip

```sh
lip install github.com/VENOM-P2-GM/BetterF3-Android
```

### Manually

1. Disable or remove any older BetterTools/BetterF3 package from LeviLauncher.
2. Download `BetterF3.mcmod` from the [latest release](https://github.com/VENOM-P2-GM/BetterF3-Android/releases/latest).
3. Import the package through LeviLauncher's mod manager and enable BetterF3.
4. Restart LeviLauncher completely, then start Minecraft.
5. Open BetterF3's configuration or HUD Editor only after the world has loaded.

BetterF3 and BetterTools install overlapping native game hooks. Keep only BetterF3 enabled when testing this package.

## Features

The port provides the compact BetterTools-style BetterF3 HUD with:

- Bedrock version, FPS, frame time, game tick time, and TPS
- Precise, block, chunk-relative, and chunk coordinates
- Optional chunk-border outlines around the player while the F3 HUD is open (toggle in Player & World settings)
- Optional **Pie Chart** widget with the frame-time split between tick, render, HUD build, and the unmeasured remainder of each frame (toggle, size, smoothing, legend, ring mode, and colors in the Pie Chart settings; draggable in the HUD Editor as *BetterF3 Pie Chart*)
- Cardinal direction, yaw, pitch, dimension, and movement speed
- World day/time, weather, combined brightness, and highest solid block
- Nearby entity totals with player/mob breakdown
- Crosshair block/entity details, face, light emission, and distance
- Android/Linux OS, memory, process RSS, CPU, display, GPU, and graphics API details
- Optional per-line backgrounds, text shadows, classic/custom colors, animation, and two-column positioning
- LeviLauncher HUD Editor placement and snapping
- Android key code 133 (F3) and an optional F3 overlay button

The release keeps the original BetterTools event bus and game-hook path because that is the runtime path tested with the target Bedrock build. All other BetterTools modules are removed from the module registry and are not compiled.

## Configuration

Configuration uses the original BetterTools-style JSON layout under the mod's LeviLauncher directory:

```text
<BetterF3 mod directory>/config/config.json
```

Only the `BetterF3` module is written under the `Modules` object. The F3 overlay and module settings can be changed through LeviLauncher's mod menu.

### Pie Chart settings

The pie chart is off by default. Enable **Pie Chart** in the *Pie Chart* category, then adjust:

| Setting | Key | Description |
| --- | --- | --- |
| Pie Chart | `m_pieChart` | Enable the frame-time pie chart widget |
| Show Legend | `m_pieLegend` | Draw the per-section label, percentage, and millisecond legend beside the chart |
| Include Unmeasured Remainder | `m_pieShowOther` | Include the *Other / Wait* slice (frame time not spent in a hooked section); turn off to renormalise the measured slices to 100% |
| Chart Background | `m_pieBackground` | Draw the HUD background behind the chart |
| Ring Chart | `m_pieRing` | Draw a ring/donut instead of a solid pie |
| Chart Diameter | `m_pieSize` | Chart diameter in pixels (40 to 220) |
| Smoothing | `m_pieSmoothing` | Exponential smoothing factor for the frame samples (0 to 0.95) |
| Tick / Render / HUD / Remainder Slice Color | `m_pieTickColor`, `m_pieRenderColor`, `m_pieHudColor`, `m_pieOtherColor` | Slice colors |
| Pie position | `hudPiePosX`, `hudPiePosY` | Position written by the HUD Editor; `-1` keeps the default lower-right placement |

### Diagnostics and Safe Mode

- Pie timing hooks (update timer + render timer) are only attached while **Pie Chart** is enabled. With the chart off the hook workload is the same as 0.3.0.
- **Safe Mode (disable telemetry hooks)** in *Version & Performance* turns off every world/HUD hook the mod installs, leaving only the settings menu and the log file. Use it to isolate a hang.
- Every load writes `BetterF3` lines to logcat (tag `BetterF3`) and to `betterf3.log` in the mod's `config` folder next to `config.json`, covering signature resolution, hook installation, module init, the first `LevelRenderer::renderLevel` pass, the first player tick, and the first HUD frame.

Bedrock does not expose its internal profiler to mods, so the slices cover only what BetterF3 can hook: `ClientInstance::update` (**Tick**), `LevelRenderer::renderLevel` (**Render**), the BetterF3 frame build itself (**HUD**), and the remaining frame interval (**Other / Wait**, which includes UI screens, GPU presentation, and vsync wait). The chart appears in the mod menu as its own **Pie Chart** category.

## Building

Requirements:

- xmake
- Android NDK r28c
- Python 3

Build the ARM64 release:

```sh
xmake f -y -p android -a arm64-v8a -m release \
  --ndk=/path/to/android-ndk-r28c \
  --ndk_sdkver=28 --ndk_stdcxx=c++_shared
xmake -r -y
```

Outputs:

```text
build/android/arm64-v8a/release/libBetterF3.so
build/android/arm64-v8a/release/BetterF3.mcmod
```

The package contains the native library, icon, and Minecraft font resource. Its manifest is generated from [`include/bettertools/Version.hpp`](include/bettertools/Version.hpp).

## Release

The package metadata is in [`lip.toml`](lip.toml). Push a matching version tag to run the Android build and attach the `.mcmod` asset:

```sh
git tag v0.4.2
git push origin v0.4.2
```

The stable release asset URL will be:

```text
https://github.com/VENOM-P2-GM/BetterF3-Android/releases/download/v0.4.2/BetterF3.mcmod
```

Experimental device-testing builds use a suffix and are marked as GitHub prereleases. For example:

```text
https://github.com/VENOM-P2-GM/BetterF3-Android/releases/download/v0.4.2-test.1/BetterF3.mcmod
```

These builds are for Android 16/Minecraft Bedrock Native validation and must not be treated as stable until a world successfully passes `Loading...`.

## Compatibility

- ARM64 Android devices only
- Android 9 or newer is recommended
- Minecraft Bedrock versions matching the included native signatures
- A game update can require refreshed signatures and offsets

## Credits and license

BetterF3 is ported from [BetterTools PR #23](https://github.com/VENOM-P2-GM/BetterTools/pull/23). The runtime and SDK structure are copied from the BetterTools repository, while this repository registers only BetterF3. Source code is released under the MIT License; see [`LICENSE`](LICENSE).
