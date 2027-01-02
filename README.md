# Long Exposure

> [!NOTE]
> The first district is playable. Explore the hillside and waterfront, or wait by the wet tram tracks to photograph headlight trails. The larger city, additional districts and production polish remain in development.

Long Exposure is a first-person photography game set in a fictional contemporary Japanese coastal city. Narrow lanes wind up from a busy commercial waterfront into quiet hillside neighborhoods. A familiar street may look a little different when you return.

The aim is to reward observation. Find a frame between rooftops, wait for the light to change and use a long exposure to record movement through the city. Subtle architectural surrealism, local weather and environmental sound are part of the [creative direction](docs/VISION.md). The visual goal is expressive colour and light on modest hardware.

## Exploring the prototype

Start on the hillside overlooking the roofs, channel and islands. Look down the long western staircase through [early-summer foliage](docs/VEGETATION.md). Follow the residential road down to the valley or climb toward the eastern spur. Look for [overhead wires](docs/INFRASTRUCTURE.md) branching to the houses, orange mirrors on blind corners and the long parallel contact wires above the tram avenue. On seed 42, take either path between the shops at X = −86 or 129.5 m toward negative Z. Follow the promenade around the basin to (120, −210) for a view across the water.

On seed 42, try the [garden passage](docs/BUILDINGS.md#yards-and-landings) from (159, −127) to (142, −102). Turn back at the bend to see the walls frame the shops. For a much tighter view of the channel, stand at (5.7, −181) and walk between the wooden storefronts toward negative Z. The slit of water widens as you reach the quay.

The detailed district spans 400 × 400 metres. The waterfront adds 11–52 m on the channel side. Tab lets you fly out over the water. The [distant shores and islands](docs/COAST.md) are scenery. Press C to compare the district alone. Press H to hide or restore facade and roof details without moving the camera. Press G to compare the same view without vegetation. Press N to see just the terraces. M temporarily replaces either view with plain, noncolliding development volumes. Use B to remove development, P to see primary roads and F10 to see the terrain before construction.

For a long descent on seed 42, follow the western road downhill to the local street near (−112, 56). Follow it east to (−92, 42) and take the concrete path toward the valley. Descend about 14 m in seven flights, past the capped walls and side gates. Turn around at the lower landing for a view up between the houses. F3 shows your coordinates in X, Y, Z order. The pairs here give X and Z in metres.

Use `--graybox` to walk a separate, authored 180 m district with houses and overhead wires. Follow them downhill to the tram street, then turn east and climb the paved cut near X = 15 m. The rotating primitives in `--reference` provide a graphics check.

The prototype uses C++26, raylib, OpenGL 3.3 and GLSL 330. The target is 60 FPS at 1920 × 1080 on a Ryzen 5 7430U with integrated Radeon Vega 7 graphics.

## Photograph the changing district

Press F to enter the viewfinder. Compose with the same precise movement and zoom as exploration.
The arrow keys select shutter duration (1/1000 s to 8 s) and ISO (50 to 800). Space opens the
shutter and holds the camera exactly still while the living scene continues. The exposure is
a time-weighted accumulation of scene-linear light. Try 1/60 s for a sharp tram and 2 s
for light trails. ISO 200 gives unity gain.
Review the result, press Enter to save a PNG and JSON sidecar, or Space to compose again.
One save can run in the background. You can leave the camera, open the gallery or switch
districts while it finishes. Wait for confirmation before saving another shot.
U opens the saved photographs; browse with Left/Right and close with U. On Linux they live in
`$XDG_DATA_HOME/long-exposure/photographs` or `~/.local/share/long-exposure/photographs`.
The camera uses the actual drawable aspect and size up to 1920×1080.
See [Photography](docs/PHOTOGRAPHY.md).

J opens the optional field notebook in the coastal scene. Visit the generated lookout,
stairs, tram street and waterfront on foot; photographs taken nearby mark observed places.
The notebook is stored per seed under the same application data directory. It does not
block walking, flight or photography behind an artificial quest or rating.
If a checkpoint fails, the game keeps unsaved notes and building ages in memory and retries.
Up to eight districts can stay in memory, including the current one. At capacity, restore
write access or return to a retained district. Resolve any save warning before quitting.
A final failed write is reported on exit and the unsaved changes cannot survive restart.

Watch two tram services, walkers and a channel launch follow independent journeys.
The [living district](docs/LIFE.md) moves at real simulation speed, independently of the
accelerated sun. [Architecture](docs/TRANSFORMATION.md) gradually changes in individual
roof and facade details; movement slows near the observer so a composed shot remains stable.
Per-seed architectural ages are checkpointed every 30 simulated seconds and at normal exit;
an explicit debug seek leaves saved ages untouched.
[Environmental sound](docs/SOUND.md) follows weather, shoreline, surfaces and nearby actors.
The sound is entirely original and does not include music.

## Light and weather

The coastal district has a local solar clock at the approximate latitude and longitude of Onomichi.
Wait at a viewpoint to watch sun and shade change, or walk between slowly moving weather regions.
The clock advances two virtual minutes per real second during exploration. Weather uses a separate
real-time clock; stopping or stepping the sun does not accelerate the weather. Seasonal dates are
held until chosen explicitly in this prototype. The initial civil hour is 16:00 JST, date day 104
and weather coordinate 850 seconds (all independently selectable).

For repeatable lighting and climate studies:

```sh
./build/release/long-exposure --coast --seed 42 --hour 17.5 --day 104 --day-rate 0
./build/release/long-exposure --coast --seed 42 --hour 5.2 --day 172 --day-rate 0 --weather-seconds 900
./build/release/long-exposure --buildings --fixed-light
```

All procedural scenes accept `--hour` (0 ≤ JST hour < 24), `--day` (0 ≤ day of an idealized
365-day year < 365, January 1 = 0), `--day-rate` (0–60 virtual minutes per real second) and
`--weather-seconds` (0 ≤ elapsed simulated real seconds < 31536000). These are independent,
optional initial conditions; none alters world geometry or moves the observer. `--fixed-light`
uses a constant scene lighting preset without the climate simulation and cannot be combined
with those clock options. F3 displays conditions at the observer, not a city-wide forecast.

Look across the tracks as rain clears. Patches of worn asphalt catch the tram lights at different angles. Close to the shops, look for horizontal wood grain, faded shutters and the changing sheen of glazed tiles. The [surface maps](docs/MATERIALS.md) ship with the game.

See [Climate](docs/CLIMATE.md) and [Lighting](docs/LIGHTING.md) for the solar coordinate convention,
weather rules, render model and limits. No historical weather data are downloaded.

`--no-shadows` or Z switches off the cast-shadow pass without disabling the ambient, sunlight,
weather or materials. `--mute` deliberately skips initializing an audio device; K toggles
mute during normal audio-enabled play. In the two built scenes, `--transform-seconds S` seeks
the architecture's independent starting ages for repeatable comparisons (`0 ≤ S < 31536000`).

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
./build/debug/long-exposure --coast --seed 22
./build/debug/long-exposure --buildings --seed 42
./build/debug/long-exposure --parcels --seed 305
./build/debug/long-exposure --streets --seed 42
./build/debug/long-exposure --roads
./build/debug/long-exposure --roads --seed 61
./build/debug/long-exposure --terrain
./build/debug/long-exposure --terrain --seed 42
./build/debug/long-exposure --graybox
./build/debug/long-exposure --reference
```

Choose one scene per launch. The default is `--coast`. Use `--buildings` for the built district alone, `--parcels` for vacant terraces, `--streets` for the complete network without plots, `--roads` for primary roads alone or `--terrain` for the original landscape. All six procedural scenes accept an optional decimal `--seed` from 0 to 4294967295 (default 42).

Substitute `release`, `relwithdebinfo` or `sanitized` for `debug` throughout. The last preset builds Debug with AddressSanitizer and UndefinedBehaviorSanitizer for project code (GCC/Clang, supported runtimes required). Each preset uses Ninja and writes `compile_commands.json` under `build/<preset>/`. For a separate Clang build on Linux:

```sh
CC=clang CXX=clang++ cmake --preset debug -B build/clang
cmake --build build/clang
ctest --test-dir build/clang --output-on-failure
```

Windows is a secondary, unverified target. Use the same Ninja presets in a C++26-capable toolchain shell and run `./build/debug/long-exposure.exe`. When moving the executable, take the staged `assets/` directory from the build with it. CMake fills in shared shader definitions during the build. Rebuild and restart after shader edits. The working directory does not matter.

To produce a portable local install tree (rather than moving just the executable):

```sh
cmake --preset release
cmake --build --preset release --parallel 2
cmake --install build/release --prefix build/package/long-exposure
./build/package/long-exposure/long-exposure
```

The packaged tree contains generated shaders, surface maps, original audio, documentation and dependency notices.
It still requires compatible OS/graphics/audio system libraries. A missing audio device is nonfatal.

## Controls

| Input | Effect |
| --- | --- |
| W / A / S / D | Move forward / left / backward / right relative to yaw |
| Left Shift / Left Ctrl | Fast / precision movement (Ctrl takes precedence) |
| Mouse | Look around; adjust `tuning::sensitivity` in `src/exploration.hpp` and rebuild to change sensitivity |
| Wheel / middle click | Zoom by 1° vertical FOV per wheel unit (20–85°) / reset to 60° |
| Tab | Detach into aerial mode / return to the saved walking view, including FOV |
| Q / E | Descend / ascend in aerial mode (up to Y = 380 m on the coast, 120 m above local grade elsewhere) |
| R | Reset to the current walking view, including the selected coastal lookout with buildings active |
| F1 | Release the cursor and pause exploration / recapture and resume |
| F2 | Procedural scenes (outside camera). Cycle shaded, elevation, slope and normal views |
| F3 | Toggle frame, camera and scene data. Starts hidden in the two built scenes. Includes frontage and sightlines, plus grid scales, mesh costs and path coordinates on the coast |
| F4 | Procedural scenes. Toggle 2 m minor and 10 m major contours |
| F5 / F6 | Procedural scenes. Regenerate with next / previous seed, wrapping at the limits |
| F7 | Procedural scenes. Toggle ridge, valley and protected region markers |
| F8 | Toggle uncapped diagnostics for at most 10 seconds, with VSync requested off and stats visible |
| F9 | Cycle road views through classes, graph, anchors, primary search and refinement, grades and cut/fill. The full network adds orientation, development depth, pedestrian links, landings and savings |
| L | With parcels active, cycle regions, site types and boundaries, access and footprints, elevation, net cut/fill, walls, rejected proposals and off. L and F9 clear each other |
| C | In `--coast`, hide or restore the surroundings. Returning restores a coastal position outside the smaller scene |
| H | With buildings visible, compare [detailed facades](docs/BUILDINGS.md) and plain massing. Both keep walls, stair guards, street equipment, wires and collision |
| G | With buildings visible, switch trees, garden plants, woodland, ground shading and trunk collision together |
| N | In `--coast` or `--buildings`, switch between the built district and bare terraces, clearing previews |
| M | With plots active, toggle diagnostic volumes. The preview hides buildings, boundaries, street infrastructure and plants. Their collision is disabled |
| B | In `--coast`, `--buildings` or `--parcels`, switch between plots and the same streets without development |
| P | In `--coast`, `--buildings`, `--parcels` or `--streets`, compare primary roads and restore the previous district. B pauses on primary roads. P and B reset L and F9 |
| F10 | In any network, compare with original terrain. C, G, H, B, P, F9, L, M and N pause until restored |
| F11 | Switch between windowed and fullscreen |
| F | Enter/leave photographic viewfinder; during capture exit also cancels the unsaved shot |
| Arrow keys | In viewfinder: Up/Down shutter, Left/Right ISO. In photograph gallery: Left/Right browse |
| Space | Open shutter in viewfinder / compose again from review |
| Enter | Save reviewed photograph and metadata |
| Backspace | Cancel an exposure or return from review to viewfinder |
| U | Open/close saved photographs |
| J | Coastal scene: open/close field notebook |
| K / - / = | Toggle mute / lower or raise sound volume by 10% |
| Z | Toggle cast shadows for lower rendering load |
| T | Procedural scenes. Hold/resume the virtual solar clock; weather keeps evolving |
| [ / ] | Step the local solar clock backward / forward by one hour |
| , / . | Change the selected seasonal date by 30 days; independent weather clock is preserved |
| V | Toggle requested VSync outside benchmark mode (on initially); the normal cap remains active |
| Esc or close window | Quit |

The resizable window requests 1280×720. The normal focused limit is 60 FPS. Losing focus releases capture, clears movement, pauses updates, ends benchmarking and lowers the limit to 10 FPS. Settings do not persist. Procedural scene hotkeys require active capture. Reference mode uses only the diagnostics, window and quit controls.

One unit is one metre. +Y is up. +X is local east (geographical west) and +Z is inland (geographical north). Local north points downhill toward the channel. Walking uses a 1.65 m eye height, 2 m/s normally and 4 m/s fast. Ground movement accelerates at 40 m/s² and brakes at 100 m/s². Hold Ctrl on foot to position the camera directly and stop as soon as you release the direction keys. Flight uses 6 and 16 m/s. Precision is 0.45 m/s in either mode. Diagonal input is normalized and looking up never slows walking. See [architecture](docs/ARCHITECTURE.md) for collision and projection conventions.

## Graphics checks and limitations

See [Graphics diagnostics](docs/GRAPHICS_DIAGNOSTICS.md) for matched seed-42 views and photographs, Release frame timings, optional Tracy profiling and external RenderDoc captures.

Enable the optional graphics tests in a graphical session (the option persists in that build tree):

```sh
cmake --preset debug -DLE_GRAPHICS_TESTS=ON
cmake --build --preset debug
ctest --preset debug -V
```

Run `ctest --preset debug -N` to list the tests in the configured build. The optional graphics checks use hidden windows, staged shaders and actual framebuffer readback. They exercise scene comparisons, regeneration, changing architecture, actor lighting, rain and photographic export. Use `-DLE_GRAPHICS_TESTS=OFF` for display-free tests. Required scene and actor shader failures stop startup. The optional cast-shadow pass can fall back to unshadowed lighting.

For a terrain pass, inspect the plain and both ridges, cycle F2, toggle contours and features, then compare F5 and F6 from the same aerial position. Return with Tab and check 1.65 m above ground. In the road scene, compare the raw and refined bends with F9. Toggle F10 while airborne, then return to the saved walking view. The optional display-free surveys write CSV to stdout and failures to stderr.

```sh
cmake --preset release
cmake --build --preset release --target road-metrics street-metrics parcel-metrics building-metrics coast-metrics vegetation-metrics
out=build/validation/roads
mkdir -p "$out"
./build/release/road-metrics 24 55 >"$out/road_metrics.csv" 2>"$out/road_metrics.log"
./build/release/road-metrics 0 127 >"$out/road_metrics_extended.csv" 2>"$out/road_metrics_extended.log"
out=build/validation/streets
mkdir -p "$out"
./build/release/street-metrics 24 55 >"$out/street_metrics.csv" 2>"$out/street_metrics.log"
./build/release/street-metrics 0 127 >"$out/street_metrics_extended.csv" 2>"$out/street_metrics_extended.log"
out=build/validation/parcels
mkdir -p "$out"
./build/release/parcel-metrics 42 42 >"$out/reference.csv"
./build/release/parcel-metrics 0 135 >"$out/districts.csv"
./build/release/parcel-metrics 300 311 >"$out/sample.csv"
out=build/validation/buildings
mkdir -p "$out"
./build/release/building-metrics 42 42 >"$out/reference.csv"
./build/release/building-metrics 0 135 >"$out/districts.csv"
./build/release/building-metrics 300 311 >"$out/sample.csv"
out=build/validation/coast
mkdir -p "$out"
./build/release/coast-metrics 0 135 >"$out/districts.csv"
./build/release/coast-metrics 300 311 >"$out/sample.csv"
out=build/validation/vegetation
mkdir -p "$out"
./build/release/vegetation-metrics 0 135 >"$out/districts.csv"
./build/release/vegetation-metrics 300 311 >"$out/sample.csv"
```

[Road metrics](docs/ROADS.md#validation) distinguish failed attempts, unavailable loops and invalid districts. [Streets and stairways](docs/STREETS.md) explains the inspection modes, how the network grows and how to interpret the accessibility measurements. [Parcels and terraces](docs/PARCELS.md) covers access, clipping, land accounting, visibility and the limits of the preview. [Buildings](docs/BUILDINGS.md) explains the architectural families, roof and collision geometry, sightlines and survey. [Coastal geography](docs/COAST.md) covers the waterfront, terrain seams and visibility across the channel. [Vegetation](docs/VEGETATION.md) covers planting, trunk contact, visibility and the cost of the full scene. Use Release for timing. Debug builds with sanitizers can take several seconds per regeneration.

For `--graybox`, walk the loop, slide along a plinth, try the wheel and reset, then fly over a roof and descend onto it. Tab back and verify the original view. Test F1, focus loss while moving, resize, F11, Esc and `./build/debug/long-exposure --reference`. Hide F3 for composition captures and keep validation files under `build/validation/graybox/`, not in source control.

For timing, use Release at 1920×1080. Check the renderer at startup. Hold the same view for several seconds, note the cap and VSync hint, then compare V and a short F8 run. Repeat above the roofs. F3 reports the last wall-clock frame interval, rolling mean and p95 (up to 120 frames), not CPU work or GPU execution time. These intervals include presentation stalls and limiter sleep. The mesh and triangle totals describe submissions, not measured GPU draw calls or visible pixels.

- Linux builds both GLFW backends by default. In a Wayland session with XWayland, `XDG_SESSION_TYPE=x11 ./build/debug/long-exposure` selects X11 for that process. For an X11-only build, configure with `-DGLFW_BUILD_WAYLAND=OFF`.
- Wayland does not expose global window positions. GLFW may warn when raylib tries to center the window or identify a monitor. Tiling, fullscreen placement and minimize notifications are compositor-dependent.
- On this Mesa 26.3.3 system, LeakSanitizer reported 128 bytes during native Wayland EGL initialization, also reproduced with just `InitWindow`/`CloseWindow`. With the optional render test enabled, `XDG_SESSION_TYPE=x11 ctest --preset sanitized` ran cleanly under XWayland with leak detection still on.
- The compositor can override presentation timing. On a hidden Hyprland workspace the XWayland fullscreen test ran at about 15 FPS with VSync requested, versus about 60 with VSync off and the limiter on. Compare on a visible desktop before inferring GPU headroom.
- Graybox collision uses conservative boxes, including the pitched roof envelope. Rails, paint and cables are visual only. Beyond the playable boundary the city is silhouette scenery, not traversable blocks.
