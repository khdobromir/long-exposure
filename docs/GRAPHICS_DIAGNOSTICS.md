# Graphics diagnostics

Use a normal Release build for comparisons, Tracy for attribution and RenderDoc for frame contents. Both `LE_TRACY` and `LE_GL_MARKERS` default to OFF. The game requires neither external tool. The optional `graphics-check` target uses the real coastal scene, simulation and photographic camera. It requires the default `BUILD_TESTING=ON`, runs separately from CTest and writes only to a new directory.

## Matched frames

From the repository root, with a display and the usual [build prerequisites](../README.md#requirements), run one case at a time. Use a clean checkout and keep each run local. The examples below share the output directory created here.

```sh
cmake --preset release -DLE_TRACY=OFF -DLE_GL_MARKERS=OFF
cmake --build --preset release --target long-exposure graphics-check
mkdir -p build/validation/graphics-diagnostics
out=$(mktemp -d build/validation/graphics-diagnostics/run.XXXXXXXX)
git rev-parse HEAD > "$out/revision"
git status --short >> "$out/revision"
grep . /sys/class/power_supply/*/online /sys/class/power_supply/*/status > "$out/power" 2>/dev/null || true
./build/release/graphics-check day "$out/day" > "$out/day.log"
./build/release/graphics-check wet "$out/wet" 2 60 > "$out/wet.log"
```

Arguments are `CASE NEW_DIRECTORY [0|1/60|2|8] [30|60]`. Zero (default) observes four seconds. The other values open the shutter for 1/60 s, two seconds or eight seconds at ISO 400. The rate sets the simulation sample frequency and requested frame cap (default 60). The short shutter uses one simulation step and only its opening 1/60 s. Tram motion is evaluated at the midpoint of that accepted interval. The drawable must stay at 1920×1080. Record display refresh, power profile, driver and any overrides alongside the logs. Raylib reports the actual window backend at startup.

- Seed 42 starts with actors, water and architectural elapsed time at zero. Solar time stays fixed while weather advances independently. The 60 warm-up frames hold the initial state, including the still in `view.png`.
- At day 188, 21.2 JST, `wet`, `rain` and `street` use the same tram viewpoint at weather seconds 195, 0 and 360. Try `shop`, `passage` or `elevated` for alternate compositions. Daylight controls are `day` (approach), `stairs` and `exit` (quay). The late-afternoon `harbour` view looks across the roofs toward the channel. Exact poses are in [graphics_check.cpp](../tools/graphics_check.cpp).
- Use `low` for paired reflections near the rails, `shutters` for the closed shop beside the tracks and `glaze` for a sloping tiled roof. The last two share the daylight clock of `day`. Local rainfall and wetness vary by position.
- Compare `run.txt`, then the stills and the actual PNG/JSON pairs in `photographs/`. Match settings, clock inputs and phase. Check motion separately in the game. Different drivers may produce different pixels. The fixture omits player input, audio, journal and saved progress. It advances a fixed step even if the machine falls behind. Gameplay uses actual bounded frame intervals.

### Reading frames.csv

Compare warm P50/P95/P99 and maxima. Inspect the first and closing photo samples separately. `run.txt` separates initialization, district work, upload submission, camera opening, readback plus worker dispatch and total time through publication. These intervals overlap. The fixture waits for publication after drawing.

| Column | Interval in milliseconds |
| --- | --- |
| cpu_ms | Active main-thread time through submission, where the OS supplies a thread clock |
| submit_ms | Elapsed update and submission time including driver stalls |
| present_ms | EndDrawing with the built-in limiter disabled, including swap, any presentation wait and event polling |
| limit_ms | Remaining time including the explicit limiter sleep |
| wall_ms | Total measured frame including waiting |
| gpu_ms | GL elapsed query around drawing through the last UI batch, read after the sequence |

GPU work overlaps CPU work. Never add those columns. Unavailable timings are NaN. GPU queries are omitted for profiler and marker builds. Use a visible, focused window or an isolated display. A compositor may override VSync, throttle hidden windows or scale the drawable. Record the actual GPU and avoid simultaneous GPU loads.

## Tracy

```sh
cmake --preset profile
cmake --build --preset profile --target long-exposure graphics-check
tracy-capture -a 127.0.0.1 -o "$out/game.tracy" &
./build/profile/long-exposure --coast --seed 42
wait
tracy-csvexport -s '|' "$out/game.tracy" > "$out/cpu.csv"
tracy-csvexport -g -s '|' "$out/game.tracy" > "$out/gpu.csv"
```

Use [Tracy 0.15.1](https://github.com/wolfpld/tracy/releases/tag/v0.15.1) tools matching the pinned client. Alternatively connect the profiler GUI directly to 127.0.0.1. Discovery broadcasts and source transfer are disabled. The profile preset uses RelWithDebInfo and builds the client from a hash-verified upstream archive. It instruments the game and comparison executable, including startup before a viewer connects. Use ordinary builds for play and CTest for regression checks. Build CLI tools separately if needed with `cmake -S build/profile/_deps/tracy-src/capture -B build/tracy-capture -G Ninja -DCMAKE_BUILD_TYPE=Release` and `cmake --build build/tracy-capture --target tracy-capture`. Substitute `csvexport` for `capture` throughout for the exporter. These upstream tools fetch additional dependencies. Keep traces private.

Walk, enter the viewfinder, expose, save and change seed. Inspect district replacement, scene submission, weather, the final batch/swap/limiter/events interval and readback on the main thread. Follow encoding and publication on the export thread. GPU zones cover submitted work inside World and separate shadow, integration and conversion passes. Streets covers the road batches. World also includes stair and terrace draws. Deferred UI batches have no separate GPU estimate. OpenGL timestamps use one context on the render thread with collection after swap. Zero timestamp precision leaves CPU profiling available. Context destruction reclaims the [pinned GL client’s](https://github.com/wolfpld/tracy/blob/460c346d4ffae20469ce628e102ba13aace947e7/public/tracy/TracyOpenGL.hpp) query objects. Long traces may drift without forced clock recalibration.

## RenderDoc

Use an external [RenderDoc installation](https://renderdoc.org/docs/getting_started/quick_start.html) with local OpenGL replay. On Linux with Wayland, use XWayland for GLX capture if native EGL capture is unavailable. The environment setting below applies to this process only. Leave it out on other platforms.

```sh
cmake --preset relwithdebinfo -B build/capture -DLE_GL_MARKERS=ON -DLE_TRACY=OFF
cmake --build build/capture --target long-exposure graphics-check
XDG_SESSION_TYPE=x11 renderdoccmd capture -w -c "$out/game" "$PWD/build/capture/long-exposure" --mute
```

Press F12 in the focused game, then quit and open the local RDC in qrenderdoc. For precise captures launch `graphics-check` with the same arguments and a fresh destination from RenderDoc. Set the working directory to the repository root. Queue a frame at launch or use [TargetControl.QueueCapture](https://renderdoc.org/docs/python_api/renderdoc/capturing.html#renderdoc.TargetControl.QueueCapture). With one swap per frame, try frame 1 of `day` for the shadow refresh, 100 of `wet` for motion, and 120 and 180 of `wet` with a two-second shutter at 60 Hz for preview and review. Confirm the selected events in replay.

OpenGL 4.3 or [KHR_debug](https://registry.khronos.org/OpenGL/extensions/KHR/KHR_debug.txt) enables groups and texture labels when the entry points are available. Inspect packed sun depth, weather inputs, world depth writes, cutouts, wire blending and moving actors. In long exposures, Actors temporarily targets Light integral (RGBA32F) with its own depth. Look for additive lens draws with depth writes off, colour-masked car depth draws and signed surface corrections. Check the Photo scene (RGBA16F) and Opaque scene depth sampler bindings. Actors restores the scene framebuffer for the remaining world passes. Accumulate light adds the full scene to the same integral before preview or conversion to Review and export (RGBA8). Check that the HUD targets the window. The [camera](PHOTOGRAPHY.md) and fixture both select scene-linear material output during capture. Check an above-one source before conversion and verify its weighted contribution in the integral. Never use capture or replay timings for gameplay comparisons.

The profiling install includes the [Tracy BSD-3-Clause notice](https://github.com/wolfpld/tracy/blob/460c346d4ffae20469ce628e102ba13aace947e7/LICENSE) and bundled client notices for LZ4, concurrentqueue, SPSCQueue, rpmalloc and libbacktrace under `licenses/tracy.txt`. RenderDoc and the Tracy analysis tools remain external.
