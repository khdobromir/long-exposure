# Stage 1A architecture

## Lifetime and input

`src/main.cpp` opens a noncopyable raylib window, then constructs either `CityScene` or the original `ReferenceScene` (`--reference`). Only the selected scene needs its shaders. Reverse destruction releases the mesh and material (including its shader), or the reference shader, before closing the context. Window or scene initialization failure returns a nonzero exit status.

The main thread samples keys, relative mouse displacement and wheel input into an `Input` value. The observer never polls devices. `DisableCursor` enters relative mode; resetting the virtual cursor **after** capture aligns GLFW's accumulator with raylib even when Wayland rejects absolute warping. Capture changes and fullscreen switches discard input for the transition frame. Focus loss and F1 release immediately cancel velocity. `EndDrawing` presents, enforces the limit and polls events. Escape and close requests use `WindowShouldClose`.

Minimized windows skip drawing and call `PollInputEvents`; the pinned GLFW backend waits there without `FLAG_WINDOW_ALWAYS_RUN`. This depends on the compositor reporting minimization. An unfocused window pauses updates, ignores hotkeys and drops to 10 FPS. Linux disables raylib's partial busy wait.

## Metres, directions and motion

`src/exploration.hpp` holds the tuning values, `View`, observer and the district's contour profile. Positions are eye coordinates in metres, Y up. Yaw zero looks along −Z, increasing toward +X; positive pitch looks up. Both use degrees. Mouse displacement changes yaw and pitch directly, never scaled by elapsed time. Yaw wraps, pitch stops at ±89° and the camera uses world up. Vertical FOV is independent of aspect; raylib's perspective projection uses the framebuffer aspect at draw time.

`Observer::update` consumes at most 100 ms per frame and discards excess time. It normalizes horizontal yaw-relative input plus any aerial vertical component. Ground velocity moves toward the target along a straight line in velocity space. The part that decreases speed uses 100 m/s² braking. The rest uses 40 m/s² acceleration, followed by any time at constant speed. Each part integrates its mean velocity and resolves collisions separately, so a reversal can reach a wall and move away within one frame. Precision walking applies the target directly and clears stored velocity. Flight retains the same 95 m/s² ramp in every mode. Blocked components are cancelled. Reported speed is actual horizontal displacement per second on foot, 3D displacement in flight.

Detaching saves the walking view and starts a short eased, collision-tested lift. Vertical input overrides the lift. The aerial view moves independently between 0.30 and 120 m above the local surface. Returning fades out over 140 ms, restores the exact saved pose and FOV at full cover, then fades back in. There is no straight-line flight through intervening buildings.

## Spatial data and collision

`src/district.cpp` authors one location, not a layout generator. A piecewise linear height profile along Z descends 18 m over two inclines separated by a level cross street. Street slabs break at the same contours used for ground contact. Houses have level plinths embedded in the slope. The central 4.4 m road, offset side streets and a 2.2 m pedestrian cut meet the flat tram district. Two pairs of rails run east-west along a 12 m road with 3 m pavements. The skyline is outside the ±90 m playable bounds.

Construction helpers emit colored faces and solid bounds from the same measurements. Simulation receives a read-only span of boxes, not the mesh. Each solid is expanded by a 0.30 m square half-footprint and the eye-to-foot/head clearances. Motion splits into steps at most 0.30 m long, resolving X, Z and Y independently to slide along walls without skipping thin obstacles. When Z motion changes eye height, the solver checks the segment inside each expanded footprint. The monotone grade lets it bisect a vertical contact with a ledge or overhang. Ground height follows the continuous profile; there is no gravity, stair solver or rigid-body simulation. Plinths are solid, not walkable surfaces. Pitched roofs use enclosing boxes. Cables and near-flush track and paint details do not block travel.

## Rendering and diagnostics

`src/scene.cpp` expands the authored faces into one static triangle mesh on startup. Only positions and byte colors are uploaded; temporary face and vertex storage is discarded. The CPU keeps the collision list. There is no per-frame mesh rebuilding, culling hierarchy or framebuffer readback. `BeginMode3D` uses 0.08–620 m clipping for the city. `reference.vert` supplies position and color for both scenes. `district.frag` derives flat normals from position derivatives, combines ambient and directional light and blends toward the clear color with distance. Geometry is in world coordinates with an identity model transform.

The reference scene still renders the grid, positive RGB axes, rotating cube, sphere and cylinder. `src/scene_state.hpp` updates its angle independently of drawing. CMake stages GLSL 330 files with `configure_file(COPYONLY)` beside each executable. The loader uses `GetApplicationDirectory`, checks files and rejects the built-in shader fallback.

`src/diagnostics.hpp` owns pacing policy and a fixed 120-sample ring. F8 temporarily removes the 60 FPS cap and requests swap interval zero; leaving, timeout or focus loss restores the VSync preference and appropriate limit. F3 shows raylib FPS and wall intervals including waiting, with mean and nearest-rank p95 reset on limit changes. CPU processing would need separate instrumentation excluding waits. GPU execution would require GPU timers; neither is measured. Submitted mesh triangles do not count overlay work or measure GPU draw calls.

## Checks

CMake scopes C++26, warnings and optional sanitizers to project targets. The pinned raylib archive includes GLFW; Linux builds both Wayland and X11 by default. Audio and automatic F12 screenshots remain disabled.

`tests/update.cpp` covers the reference update, benchmark policy and rolling statistics. `tests/exploration.cpp` checks movement, limits, collision, transitions and a complete downhill/return route without a window. The optional `tests/render.cpp` reads the real back buffer before swap for both scenes. It detects missing assets and empty or incorrect output, not full visual correctness. See the [README](../README.md) for builds, manual validation and platform caveats.
