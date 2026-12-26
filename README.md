# Long Exposure

An experimental first-person photography game set in a fictional contemporary Japanese city. See [the vision](docs/VISION.md) for the creative direction.

**Stage 0 — technical foundation.** The executable is a rendering check, not a playable prototype. A fixed perspective camera looks at a rotating cube, sphere, cylinder, grid and RGB axes. No exploration, city simulation, weather or photography is implemented.

## Requirements

- CMake 4.1+, Ninja, and a C/C++ toolchain with C++26 mode. Tested on Linux with GCC 16.2.1 and Clang 23.1.7, both using libstdc++ 16. Support for the entire C++26 standard is not assumed.
- Desktop OpenGL 3.3 and GLSL 330 or newer. A display is needed for the application and optional render test, not the update test.
- Linux: OpenGL development files, pkg-config, Wayland client/cursor/EGL libraries, `wayland-scanner`, xkbcommon and X11 development files. Relevant Arch packages include `libglvnd`, `mesa` (AMD), `pkgconf`, `wayland`, `libxkbcommon`, `libx11`, `libxext`, `libxrandr`, `libxinerama`, `libxcursor` and `libxi`. XWayland requires `xorg-xwayland` at runtime.
- Network access on first configuration of each build directory. CMake FetchContent verifies and caches [raylib 6.2](https://github.com/raysan5/raylib/tree/02566453880e06bec97f5b8160fa6fe1e98397ca) at `02566453880e06bec97f5b8160fa6fe1e98397ca`, including its bundled GLFW 3.5.1. No system raylib or GLFW is required. The archive SHA-256 is in `CMakeLists.txt`.

## Build and run

From the repository root:

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
./build/debug/long-exposure
```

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
| F3 | Toggle FPS, last frame time in milliseconds and requested VSync state |
| F11 | Switch between windowed and fullscreen |
| V | Toggle the VSync hint (on initially); the frame cap remains active |
| Esc or close window | Quit |

The window requests 1280×720 and is resizable. The focused cap is 60 FPS. Losing focus pauses rotation and lowers the cap to 10 FPS. The compositor can override window geometry and presentation timing.

## Graphics checks and limitations

Enable the optional GPU test in a graphical session (the option persists in that build tree):

```sh
cmake --preset debug -DLE_GRAPHICS_TESTS=ON
cmake --build --preset debug
ctest --preset debug -V
```

This opens a hidden window, loads the staged shaders from a different working directory and checks a shaded pixel. Use `-DLE_GRAPHICS_TESTS=OFF` to return to display-free tests. For manual checks, resize the window, try each hotkey, switch focus and close it. Missing or broken shaders should prevent startup, not fall back to default shading.

- Linux builds both GLFW backends by default. In a Wayland session with XWayland, `XDG_SESSION_TYPE=x11 ./build/debug/long-exposure` selects X11 for that process. For an X11-only build, configure with `-DGLFW_BUILD_WAYLAND=OFF`.
- Wayland does not expose global window positions. GLFW may warn when raylib tries to center the window or identify a monitor. Tiling, fullscreen placement and minimize notifications are compositor-dependent.
- On this Mesa 26.3.3 system, LeakSanitizer reported 128 bytes during native Wayland EGL initialization, also reproduced with just `InitWindow`/`CloseWindow`. With the optional render test enabled, `XDG_SESSION_TYPE=x11 ctest --preset sanitized` ran cleanly under XWayland with leak detection still on.
- The cap is not a benchmark. Stable 1080p60 gameplay and power consumption have not been measured. See [architecture](docs/ARCHITECTURE.md) for the current scope.
