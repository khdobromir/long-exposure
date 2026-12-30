# Working on Long Exposure

This is an atmospheric first-person photography game. Read README, docs/ARCHITECTURE.md, docs/VISION.md and the affected code, tests and subsystem docs before changing behavior. For district work include PARCELS, BUILDINGS and COAST, for terrain, streets or development include TERRAIN, ROADS and STREETS, and for planting include VEGETATION.

## Priorities

In order, protect correctness, data integrity and stability, then artistic quality and photographic expression, gameplay and player experience, maintainability, measured performance and efficient development. Give atmosphere and visual coherence room to develop.

- Target predictable 60 FPS at 1920×1080 on Ryzen 5 7430U / Radeon Vega 7 in optimized gameplay. Evaluate maximum quality independently. Keep a high-quality reference before reductions. Explore scalable shadows, reflections, atmosphere, occlusion, indirect light, materials, vegetation, AA, distance, post-processing and resolution as concrete features need controls. Avoid a speculative settings framework.
- Isolated experiments may exceed budget. Measure, explain and document regressions. Interrupt art for demonstrated instability, excessive memory, impractical interaction, unreliable visual evaluation, incorrect photographs, severe pacing or synchronization issues or a development blocker. Otherwise preserve useful techniques and defer systematic optimization. Measure before optimizing.

## Engineering and dependencies

- Use English for code, comments and documentation. Keep C++26 features verified with GCC and Clang, raylib, OpenGL 3.3 and GLSL 330 unless explicitly revisiting the baseline. Consider Linux and future Windows compatibility. Use out-of-source Ninja builds and target-scoped CMake settings.
- Prefer direct calls, small value types, explicit ownership and RAII. Keep the last complete district on replacement failure. Destroy GPU resources before context shutdown. Preserve display-independent updates, deterministic generation, independent clocks and existing play. Avoid general engine layers, per-frame allocation, spinning and needless background drawing.
- Before a substantial custom system, check existing dependencies, maintained solutions, upstream headers, official docs and relevant literature. This includes graphics and tools, asset preparation, image, color, type and audio processing, geometry, generation, simulation, animation, spatial algorithms and data management. Skip broad research for routine work or settled choices.
- Compare quality, fit, overlap, API stability, maintenance, integration, build, platforms, runtime, memory and rights. Try the smallest meaningful proof first. Prefer mature solutions with a real advantage. Custom work suits distinctive gameplay, unmet needs or a simpler, more maintainable or legally viable solution. Challenge weak choices with upstream evidence, comparable results and migration costs. Record recommendations and obtain agreement before replacing a selected technology or changing architecture. Decide routine details autonomously.
- Record each substantial dependency's role (runtime, offline authoring, build, diagnostics or reference), required features, boundary, overlap, benefit, acceptance and rejection criteria, version, direct and transitive licenses, distribution obligations and removal or fallback. Prefer offline processing when sufficient. Reuse project targets. Pin fetched sources to immutable revisions with archive hashes. Avoid global game libraries, duplicate copies, forks and persistent patches. Never edit fetched sources.
- Before adoption check enabled options and bundled components, static and dynamic linking, redistribution, attribution and change notices. Preserve notices and maintain concise third-party credits for shipped components. Separate development tools from shipped code. Verify generated asset rights, fonts, textures, references, shaders and LUT provenance independently. Leave project licensing to a separate decision.

## Verification by risk

1. **Fast development.** Build affected targets and run focused tests and representative behavior. Reuse fixtures. Cover meaningful logic and defects without elaborate harnesses. Typical commands are `cmake --preset debug`, `cmake --build --preset debug`, `ctest --preset debug` and `./build/debug/long-exposure`.
2. **Targeted regression.** At delivery check relevant Debug, Release, RelWithDebInfo or sanitized builds, warnings, CTest and subsystem acceptance. For rendering configure with `-DLE_GRAPHICS_TESTS=ON` and use a display (see README for Wayland). Preserve existing automated coverage. Investigate failures and identify skipped or unavailable checks.
3. **Extended subsystem acceptance.** Run affected Release surveys below for generator or shared geometry changes. Automate structural checks, inspect exceptions and repeat representative seeds excluding timing fields. Keep sweeps separate from ordinary CTest. Road integration means actual routing/terrain work. A library, profiling, UI or grading change alone does not trigger geometry sweeps.
4. **Major integration.** Revisit all affected surveys and cross-system invariants, clean builds, distribution, ordinary play, resource replacement and shutdown, photographs and representative performance.

Keep the default `--coast` and diagnostic modes `--buildings`, `--parcels`, `--streets`, `--roads`, `--terrain`, `--graybox` and `--reference`. Preserve shared walking/render triangulation, original F10 terrain, every road class limit, final ground, utility clearances and continuous views. Build opt-in targets with `cmake --build --preset release --target <target>` and run `./build/release/<target> first last`.

| Area | Targets and inclusive seeds | Inspect |
| --- | --- | --- |
| Routing | road-metrics 24–55 plus 60, 61, 88, 305 | Gates both ways, long western stair, B, P, F10 |
| Expanded networks | Also street-metrics 24–55 plus 6, 91, 102, 111, 305. Shared routing requires both surveys on 0–135 | Grades, stairs and returns |
| Parcels | parcel-metrics 42, 24–55, 0–135, 300–311, 305 | Gates, stair, B, P, F10, L/M |
| Architecture | building-metrics 0–135 and 300–311 | Matched roofs, stairs, entrances, N/M, B, P, F10 and aerial return |
| Coast | coast-metrics over the same two ranges | Lookout, stairs, approaches, quay, channel and comparison returns |
| Vegetation | vegetation-metrics, building-metrics and coast-metrics over both ranges | Roof, water and shore views, G in both built scenes with H/C/N/M where available, flight and walking return, moving silhouettes, wire depth and frame times. V remains VSync |

## Graphics and evidence

- Prefer Tracy for CPU/GPU work, pacing, allocations, synchronization, initialization, district builds, rendering and photo export. Distinguish active CPU and GPU time, transfers, synchronization, presentation and limiting. Measure representative performance separately on target hardware when possible.
- Prefer external RenderDoc for frame regressions, draws, shaders, materials, attachments, shadows, depth, blending, HDR, color, post-processing and photo buffers. Never use capture timings as gameplay results. Keep both tools optional for players. Routine unrelated changes need neither.
- Match pose, seed, clocks, weather, actor phase, exposure, drawable and rendering settings. Inspect stills, motion and saved photographs as relevant across daylight, night and adverse weather. Judge composition, light, depth, material readability, color, silhouettes, temporal stability, atmosphere, identity and photographic expression separately from automated correctness. Usually use 5–10 seeds when variety matters and show at most about ten matched pairs. Expand for specific defects.
- Work in verifiable increments. Reuse valid measurements. Avoid repeat audits, long session exports, duplicate investigations, concurrent GPU benchmarks, redundant frameworks, unrelated cleanup, galleries and archives. Keep generated data under descriptive paths such as `build/validation/roads/`. Preserve earlier evidence. Before long validation or a context boundary leave a short local checkpoint with branch, revision, completed and pending edits, issues, evidence, commands and exact next action.

## Documentation and Git

Update affected docs for controls, behavior, architecture and dependencies. Keep public docs, examples, comments and commits about the project. Separate creative intent from working features. Keep internal plans, milestone names and historical reports private. While unfinished retain a short GitHub NOTE below the README title. Review after substantial work and before pushing. Update only for meaningful playable changes in a related commit.

- Automatically commit and push completed, validated work to the current branch unless instructed otherwise. Follow [Conventional Commits 1.0.0](https://www.conventionalcommits.org/en/v1.0.0/) with concise imperative English subjects, meaningful scopes and a descriptive body after a blank line. Keep independent changes atomic and buildable.
- Review staged paths, diffs and git status each time. Exclude unrelated edits, generated evidence, local configuration, credentials, private references, plans and session exports. No AI attribution or automated co-author trailers. Never force-push, rewrite published history or bypass hooks without explicit authorization.
- Report hashes, subjects and push results concisely. Distinguish implementation, verified correctness, visual inspection, target measurements, limitations and deferred work.
