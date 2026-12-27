# Long Exposure

An experimental first-person photography game set in a fictional contemporary Japanese city. See [the vision](docs/VISION.md) for the creative direction.

**Stage 1B.2 — primary roads.** Start on a bend below the western overlook. Follow the winding residential street downhill to the valley, cross to the eastern spur or take a return road to the tram avenue on the northern plain. The default 400 × 400 m district has two alternative connections on seed 42. See [roads](docs/ROADS.md) for generation, limits and measurements.

Use `--terrain` to explore the original [coastal terrain](docs/TERRAIN.md) independently, or press F10 in the road scene to compare the same view before and after construction.

**Stage 1A.1 comparison scene.** Use `--graybox` to explore a fixed 180 × 180 m hillside district on foot or from above. Start between detached houses facing downhill toward the city. Follow the wires to the tram street, turn east, then climb the narrow paved cut at X ≈ 15 m to return to the crest. At the middle cross street, look downhill over the low parapet beside the cut. For the original rotating primitives and shader check, launch with `--reference`.

This is a scale, navigation and composition prototype. There are no interiors, moving trams, photography mechanics, weather or simulation of the wider city.

## Requirements

- CMake 4.1+, Ninja, and a C/C++ toolchain with C++26 mode. Tested on Linux with GCC 16.2.1 and Clang 23.1.7, both using libstdc++ 16. Support for the entire C++26 standard is not assumed.
- Desktop OpenGL 3.3 and GLSL 330 or newer. A display is needed for the application and optional render test, not the simulation tests.
- Linux: OpenGL development files, pkg-config, Wayland client/cursor/EGL libraries, `wayland-scanner`, xkbcommon and X11 development files. Relevant Arch packages include `libglvnd`, `mesa` (AMD), `pkgconf`, `wayland`, `libxkbcommon`, `libx11`, `libxext`, `libxrandr`, `libxinerama`, `libxcursor` and `libxi`. XWayland requires `xorg-xwayland` at runtime.
- Network access on first configuration of each build directory. CMake FetchContent verifies and caches [raylib 6.2](https://github.com/raysan5/raylib/tree/02566453880e06bec97f5b8160fa6fe1e98397ca) at `02566453880e06bec97f5b8160fa6fe1e98397ca`, including its bundled GLFW 3.5.1. No system raylib or GLFW is required. The archive SHA-256 is in `CMakeLists.txt`.

## Build and run

From the repository root:

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
./build/debug/long-exposure
./build/debug/long-exposure --roads
./build/debug/long-exposure --roads --seed 61
./build/debug/long-exposure --terrain
./build/debug/long-exposure --terrain --seed 42
./build/debug/long-exposure --graybox
./build/debug/long-exposure --reference
```

Choose one scene per launch. Roads are the default. Both procedural scenes accept an optional decimal `--seed` from 0 to 4294967295 (default 42).

Substitute `release`, `relwithdebinfo` or `sanitized` for `debug` throughout. The last preset builds Debug with AddressSanitizer and UndefinedBehaviorSanitizer for project code (GCC/Clang, supported runtimes required). Each preset uses Ninja and writes `compile_commands.json` under `build/<preset>/`. For a separate Clang build on Linux:

```sh
CC=clang CXX=clang++ cmake --preset debug -B build/clang
cmake --build build/clang
ctest --test-dir build/clang --output-on-failure
```

Windows is a secondary, unverified target. Use the same Ninja presets in a C++26-capable toolchain shell and run `./build/debug/long-exposure.exe`. Keep `assets/` beside the executable when moving it. Rebuild and restart after shader edits; the working directory does not matter.

## Controls

| Input | Effect |
| --- | --- |
| W / A / S / D | Move forward / left / backward / right relative to yaw |
| Left Shift / Left Ctrl | Fast / precision movement (Ctrl takes precedence) |
| Mouse | Look around; adjust `tuning::sensitivity` in `src/exploration.hpp` and rebuild to change sensitivity |
| Wheel / middle click | Zoom by 1° vertical FOV per wheel unit (20–85°) / reset to 60° |
| Tab | Detach into aerial mode / return to the saved walking view, including FOV |
| Q / E | Descend / ascend in aerial mode (120 m above local grade maximum) |
| R | Reset to the current scene’s walking view |
| F1 | Release the cursor and pause exploration / recapture and resume |
| F2 | Roads and terrain. Cycle shaded, elevation, slope and normal views |
| F3 | Toggle frame, scene and camera diagnostics (initially visible) |
| F4 | Roads and terrain. Toggle 2 m minor and 10 m major contours |
| F5 / F6 | Roads and terrain. Regenerate with next / previous seed, wrapping at the limits |
| F7 | Roads and terrain. Toggle ridge, valley and protected region markers |
| F8 | Toggle uncapped diagnostics for at most 10 seconds, with VSync requested off and stats visible |
| F9 | Roads only. Cycle final, classes, graph, anchors, raw search, refined centrelines, profile grade and cut/fill |
| F10 | Roads only. Toggle original terrain and integrated roads, including walking contact. F9 pauses during comparison |
| F11 | Switch between windowed and fullscreen |
| V | Toggle requested VSync outside benchmark mode (on initially); the normal cap remains active |
| Esc or close window | Quit |

The resizable window requests 1280×720. The normal focused limit is 60 FPS. Losing focus releases capture, clears movement, pauses updates, ends benchmarking and lowers the limit to 10 FPS. Settings do not persist. Procedural scene hotkeys require active capture. Reference mode uses only the diagnostics, window and quit controls.

One unit is one metre. +Y is up, +X east, −Z north (generally downhill). Walking uses a 1.65 m eye height, 2 m/s normally and 4 m/s fast. Ground movement accelerates at 40 m/s² and brakes at 100 m/s². Hold Ctrl on foot to position the camera directly and stop as soon as you release the direction keys. Flight uses 6 and 16 m/s. Precision is 0.45 m/s in either mode. Diagonal input is normalized and looking up never slows walking. See [architecture](docs/ARCHITECTURE.md) for collision and projection conventions.

## Graphics checks and limitations

Enable the optional GPU test in a graphical session (the option persists in that build tree):

```sh
cmake --preset debug -DLE_GRAPHICS_TESTS=ON
cmake --build --preset debug
ctest --preset debug -V
```

The render test opens a hidden window, loads staged shaders from a different working directory and samples the reference cube, the graybox, the terrain and the roads across visualization modes and rebuilds. Use `-DLE_GRAPHICS_TESTS=OFF` to return to display-free tests. Missing shaders must stop the corresponding scene from starting.

For a terrain pass, inspect the plain and both ridges, cycle F2, toggle contours and features, then compare F5 and F6 from the same aerial position. Return with Tab and check 1.65 m above ground. In the road scene, compare the raw and refined bends with F9. Toggle F10 while airborne, then return to the saved walking view. The optional display-free survey writes CSV to stdout and connection failures to stderr.

```sh
cmake --preset release
cmake --build --preset release --target road-metrics
out=build/validation/stage-1b2
mkdir -p "$out"
./build/release/road-metrics 24 55 >"$out/road_metrics.csv" 2>"$out/road_metrics.log"
./build/release/road-metrics 0 127 >"$out/road_metrics_extended.csv" 2>"$out/road_metrics_extended.log"
```

[Road metrics](docs/ROADS.md#validation) distinguish failed attempts, unavailable loops and invalid districts. Use Release for timing. Debug builds with sanitizers can take several seconds per regeneration.

For `--graybox`, walk the loop, slide along a plinth, try the wheel and reset, then fly over a roof and descend onto it. Tab back and verify the original view. Test F1, focus loss while moving, resize, F11, Esc and `./build/debug/long-exposure --reference`. Hide F3 for composition captures and keep validation files under `build/validation/stage-1a/`, not in source control.

For timing, use Release at 1920×1080. Check the renderer at startup. Hold the same view for several seconds, note the cap and VSync hint, then compare V and a short F8 run. Repeat above the roofs. F3 reports the last wall-clock frame interval, rolling mean and p95 (up to 120 frames), not CPU work or GPU execution time. These intervals include presentation stalls and limiter sleep. The mesh and triangle totals describe submissions, not measured GPU draw calls or visible pixels.

- Linux builds both GLFW backends by default. In a Wayland session with XWayland, `XDG_SESSION_TYPE=x11 ./build/debug/long-exposure` selects X11 for that process. For an X11-only build, configure with `-DGLFW_BUILD_WAYLAND=OFF`.
- Wayland does not expose global window positions. GLFW may warn when raylib tries to center the window or identify a monitor. Tiling, fullscreen placement and minimize notifications are compositor-dependent.
- On this Mesa 26.3.3 system, LeakSanitizer reported 128 bytes during native Wayland EGL initialization, also reproduced with just `InitWindow`/`CloseWindow`. With the optional render test enabled, `XDG_SESSION_TYPE=x11 ctest --preset sanitized` ran cleanly under XWayland with leak detection still on.
- The compositor can override presentation timing. On a hidden Hyprland workspace the XWayland fullscreen test ran at about 15 FPS with VSync requested, versus about 60 with VSync off and the limiter on. Compare on a visible desktop before inferring GPU headroom.
- Graybox collision uses conservative boxes, including the pitched roof envelope. Rails, paint and cables are visual only. Beyond the playable boundary the city is silhouette scenery, not traversable blocks.
