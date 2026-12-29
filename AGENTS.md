# Working on Long Exposure

Long Exposure is an atmospheric first-person photography game. The application defaults to the coastal landscape (`--coast`). Keep `--buildings` for the built district alone, `--parcels` for terraces, `--streets` for the complete street network, `--roads` for terrain-aware primary roads, `--terrain` for the unmodified landscape, `--graybox` for the authored district and `--reference` for reference graphics checks. Read `README.md`, `docs/ARCHITECTURE.md`, `docs/VISION.md`, `docs/PARCELS.md`, `docs/BUILDINGS.md`, `docs/COAST.md` and the relevant source before changing behavior. Read `docs/TERRAIN.md`, `docs/ROADS.md` and `docs/STREETS.md` before changing terrain, streets or development. Consult the pinned upstream headers or official documentation when API behavior matters.

- Use C++26 features verified on GCC and Clang, raylib, OpenGL 3.3 and GLSL 330. Keep code, comments and documentation in English. Use clear names, explicit ownership, RAII and small value types. Release GPU resources before the context closes.
- Keep updates independent of drawing and testable without a display. Prefer direct raylib calls and simple composition over general-purpose engine layers. Preserve existing behavior; avoid unrelated edits, speculative systems and unrequested features.
- Target predictable 60 FPS at 1920×1080 on Ryzen 5 7430U / Vega 7. Avoid per-frame heap work, busy loops and unnecessary background rendering. Measure before optimizing. Keep Windows portability in mind.
- Use target-scoped CMake options and Ninja out of source. Pin external source revisions and verify archive hashes in `CMakeLists.txt`. Do not edit fetched sources or require a global raylib install. Keep generated files under `build/`.

Run `cmake --preset debug`, `cmake --build --preset debug`, `ctest --preset debug` and `./build/debug/long-exposure`. Substitute `release`, `relwithdebinfo` or `sanitized` as appropriate. For rendering changes, configure with `-DLE_GRAPHICS_TESTS=ON` and test with a display; see the README for Wayland caveats.

Add regression coverage for meaningful logic. Verify changes with relevant builds, tests, warnings and `git status`; report anything not run or failing. Update the relevant documentation when controls, behavior, dependencies or architecture change.

For routing or integration changes, build the opt-in Release `road-metrics` target. Check seeds 24–55 and the regression cases 60, 61, 88 and 305. For expanded networks, also run Release `street-metrics` for 24–55 and check 6, 91, 102, 111 and 305. For parcel changes run Release `parcel-metrics` for 42, 24–55, 0–135, 300–311 and 305. Verify repeatability without timing fields. For shared routing changes confirm road and street metrics on 0–135. Inspect both directions through gates, the long western staircase, B, P, F10 and L/M. For architectural changes run Release `building-metrics` for 0–135 and 300–311, repeat representative seeds without timing fields and inspect matched views of roofs, stairs and entrances. Check N and M together with B, P, F10 and aerial return. For coastal changes run Release `coast-metrics` for 0–135 and 300–311, repeat representative seeds without timing fields and inspect the lookout, stairs, approaches, quay, channel and comparison returns. Keep extended sweeps separate from normal CTest. Preserve the shared terrain triangulation for rendering and walking, the original field for F10 and the hard limits for every road class.

For vegetation changes read `docs/VEGETATION.md` and preserve the final ground, utility clearances and continuous views. Build `cmake --build --preset release --target vegetation-metrics building-metrics coast-metrics`. Run each executable under `build/release/` with `0 135` and `300 311`. Check non-timing repeats and compare roof, water and shore directions. Inspect G in both built scenes, including H, C, N, M, flight and walking return. Check foliage silhouettes in motion, wire depth and frame times on a display. V remains VSync.

## Documentation

Keep public documentation, examples, source comments and commit messages about the project, without internal milestone identifiers or development plans. Use descriptive validation paths such as `build/validation/roads/`. Distinguish creative intentions from working features.

While the project is unfinished, keep a short GitHub NOTE immediately below the README title. Review it after substantial work and before pushing. Change it only when the playable status changes meaningfully. Include the update in a related feature or documentation commit. Never dedicate a commit to the note.

## Git workflow

- Automatically commit and push completed, validated work to the current working branch unless explicitly instructed otherwise.
- Follow [Conventional Commits 1.0.0](https://www.conventionalcommits.org/en/v1.0.0/). Write messages in English with a concise, imperative subject and a meaningful scope where appropriate. After a blank line, always include a descriptive body explaining what changed and, where relevant, why.
- Separate logically independent changes into atomic commits. Keep each commit coherent and buildable where practical, without excessive fragmentation.
- Review the staged diff and file list before every commit. Never include unrelated user changes, generated artifacts, local configuration or credentials.
- Do not add AI attribution or automated `Co-authored-by` trailers.
- Never force-push, rewrite published history or bypass Git hooks without explicit authorization.
- Report commit hashes, subjects and push results upon completion.
