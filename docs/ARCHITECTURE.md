# Stage 0 architecture

The project builds a single desktop application. It uses raylib's bundled GLFW backend and OpenGL 3.3. There is no game engine layer, player controller or world simulation.

## Lifetime and frame loop

`src/main.cpp` owns a noncopyable window, then a `ReferenceScene`, then plain `SceneState`. The window creates the graphics context. Destruction in reverse order releases the scene shader before closing the window. Failed window or shader initialization returns a nonzero exit status.

The main thread handles keys, updates the state, draws the scene and optionally draws statistics. `EndDrawing` presents the frame, enforces raylib's frame limit and polls input. The limit changes only when necessary (60 FPS focused, 10 unfocused). VSync is a separate swap-interval request. Linux builds disable raylib's partial busy wait to favor sleep over spinning; OS scheduling can still introduce jitter.

When raylib reports minimization, the loop skips drawing and calls `PollInputEvents`. The pinned desktop backend waits for events while minimized because `FLAG_WINDOW_ALWAYS_RUN` is unset. This depends on the window manager reporting minimization. Unfocused windows stop updating the scene and ignore the application hotkeys. Escape and window close are handled through `WindowShouldClose`.

`src/scene_state.hpp` holds only the cube's angle. A variable step uses elapsed seconds from the previous frame, limited to 100 ms to avoid a large jump after stalls. Excess time is discarded rather than simulated later. This is a timing demonstration, not a fixed-step simulation.

## Rendering and assets

`src/scene.cpp` draws a ground plane, grid and positive X/Y/Z markers (red/green/blue) with raylib, then a cube, sphere and cylinder with a shared external shader. `BeginMode3D` uses the current framebuffer aspect, so there is no fixed-resolution intermediate texture to rebuild on resize. The camera stays fixed. The vertex shader transforms positions with raylib's `mvp`; the fragment shader derives a face normal from position derivatives for flat shading.

CMake stages both GLSL files under `assets/shaders/` in each Ninja build directory with `configure_file(COPYONLY)`. Shader edits trigger reconfiguration on build. The loader uses `GetApplicationDirectory`, checks both files, and rejects invalid shaders and raylib's default program fallback. No hot reload, asset database or installation layout is provided.

## Build and checks

`CMakeLists.txt` scopes C++26, warnings and optional sanitizers to project executables. FetchContent downloads the hashed raylib archive once per build tree. GLFW comes from that archive; Linux enables Wayland and X11. Audio and automatic F12 screenshots are disabled. The Ninja presets use separate single-configuration directories, not a multi-configuration installation layout.

`tests/update.cpp` checks rotation across different frame rates, focus loss and long stalls. `tests/render.cpp` optionally draws the real scene into a hidden OpenGL window, reads the back buffer before swap and checks the center of the cube. It catches missing assets, fallback rendering and an empty frame, not full visual correctness. It depends on the reference camera and cube material. Window transitions and frame pacing still need separate validation. See the [README](../README.md) for commands and platform limitations.
