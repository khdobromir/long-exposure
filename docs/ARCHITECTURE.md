# Architecture

## Lifetime and input

`src/main.cpp` validates arguments with `src/options.hpp`, opens a noncopyable raylib window, then constructs a `TerrainScene` for `Scene::coast` (default), `Scene::buildings`, `Scene::parcels`, `Scene::streets`, `Scene::roads` or `Scene::terrain`, `CityScene` with `--graybox` or `ReferenceScene` with `--reference`. Only the selected scene needs its shaders. Reverse destruction releases scene resources before closing the context. Window or scene initialization failure returns a nonzero exit status.

The main thread samples keys, relative mouse displacement and wheel input into an `Input` value. The observer never polls devices. After scene construction the window drains pending resize and absolute cursor entry events before the first capture. This keeps the initial XWayland window centre out of the first relative delta. `DisableCursor` enters relative mode. Resetting the virtual cursor **after** capture aligns GLFW's accumulator with raylib even when Wayland rejects absolute warping. Capture changes and fullscreen switches discard input for the transition frame. Focus loss and F1 release immediately cancel velocity. `EndDrawing` presents, enforces the limit and polls events. Escape and close requests use `WindowShouldClose`.

Minimized windows skip drawing and call `PollInputEvents`; the pinned GLFW backend waits there without `FLAG_WINDOW_ALWAYS_RUN`. This depends on the compositor reporting minimization. An unfocused window pauses updates, ignores hotkeys and drops to 10 FPS. Linux disables raylib's partial busy wait.

## Metres, directions and motion

`src/exploration.hpp` holds the tuning values, `View`, observer and the district's contour profile. Positions are eye coordinates in metres, Y up. Yaw zero looks along −Z, increasing toward +X; positive pitch looks up. Both use degrees. Mouse displacement changes yaw and pitch directly, never scaled by elapsed time. Yaw wraps, pitch stops at ±89° and the camera uses world up. Vertical FOV is independent of aspect; raylib's perspective projection uses the framebuffer aspect at draw time.

`Observer::update` consumes at most 100 ms per frame and discards excess time. It normalizes horizontal yaw-relative input plus any aerial vertical component. Ground velocity moves toward the target along a straight line in velocity space. The part that decreases speed uses 100 m/s² braking. The rest uses 40 m/s² acceleration, followed by any time at constant speed. Each part integrates its mean velocity and resolves collisions separately, so a reversal can reach a wall and move away within one frame. Precision walking applies the target directly and clears stored velocity. Flight retains the same 95 m/s² ramp in every mode. Blocked components are cancelled. Reported speed is actual horizontal displacement per second on foot, 3D displacement in flight.

Detaching saves the walking view and starts a short eased, collision-tested lift. Vertical input overrides the lift. The aerial view maintains 0.30 m clearance. The coast has an absolute ceiling of 380 m and the other scenes allow 120 m above the local surface. Returning fades out over 140 ms, restores the exact saved pose and FOV at full cover, then fades back in. There is no straight-line flight through intervening buildings.

## Spatial data and collision

### Terrain

The display-independent `terrain::Field` owns the height samples. The authoring data in `src/coast.cpp` describes the coastal plain, ridges, valley and overlook. The generator and geometry builder run at startup and on seed changes. [Terrain](TERRAIN.md) details the model, triangulation, query units and memory footprint.

The terrain path supplies a field to `Observer::update` with no district boxes. Each integrated displacement clamps X and Z to the grid with a 0.30 m inset, except at the active waterfront described below. It then evaluates contact there. Ground motion sets eye height directly. Flight clamps eye Y to the local altitude limits. This works in both horizontal directions without a monotonicity assumption. Only the graybox uses the box solver below.

F5 and F6 rebuild synchronously before the observer update. A successful replacement reprojects the active pose and, in flight, the saved walking pose. Lift and fade continue normally. After relocation the active walking view is already authoritative. A failed mesh upload leaves the previous complete scene active.

### Primary streets

The `geography` library runs without a window. [Roads](ROADS.md) describes the search, refinement and measurements. `routing.cpp` answers a single directed terrain request. `roads.cpp` chooses sites and assembles a graph, using `road_geometry.cpp` for fillets, profiles and validation. `Network` retains anchor identities, graph samples, successful raw routes and diagnostics. Node and edge indices belong to that network.

`road_surface.cpp` blends profiles and shoulders into a fresh field, corrects grades on crossed triangles and partitions the mesh. The observer samples this field directly. Draw batches never define collision. On standalone networks a walking reset selects a point a quarter of the way along the first edge from the overlook, looking downhill. The original terrain uses its own spawn.

`TerrainScene::rebuild` constructs replacements locally, checks surface grades, uploads all parts and swaps ownership on success. A rejected connection leaves a diagnostic in the network. A failed scene rebuild retains the previous field and meshes. F10 lazily uploads the original mesh, switches both rendering and contact, and resettles the observer. A seed change during comparison rebuilds both versions. Old parts release their GPU handles while the context is live.

### Local streets and pedestrian access

[Streets and stairways](STREETS.md) describes the orientation samples, bounded street growth and shortcut scoring. `streets::grow` keeps the primary graph intact and splits a copy at existing profile samples. The expanded graph owns all walkable routes. A vehicle-compatible search skips passages and stairs. Graph incidence and the temporary corridor index are refreshed as the graph changes. No path search runs during movement.

`stairs.cpp` fits flights and builds one mesh for all steps. The field stores the stair profiles and a byte per terrain vertex for nearby lookup when stairs exist. `sample` still reports the underlying triangles. `ground` supplies continuous contact on the decks and landings and blends into those triangles just outside. Both walking and flight use this query, including the saved return position.

In the complete scene, P rebuilds the same seed with primary roads alone or restores the expanded graph. F10 suspends P and F9 while the original surface is active. Failed replacements keep the prior scene and comparison state. Successful comparisons resettle the observer and preserve orientation and zoom.

### Sites and terraces

After street integration, `parcels::develop` consumes the field and the expanded graph through const references. The field stores a shared immutable plan with regions, sites, gates, retaining edges and a local index. `parcel_mesh.cpp` clips both road and ground batches, appends retained fragments and produces separate terrace and preview batches. A metre-resolution texture carries land labels and approach paint. See [Parcels and terraces](PARCELS.md) for tolerances and measurements.

Walking resolves a disc against retaining edges before sampling contact. Flight stays above the active surface. The cut faces of terrace pads have no separate flight barrier. With architecture visible, solid yard walls and stair guards block both walking and flight up to their local height. B regenerates the street baseline. P preserves that choice while showing the primary comparison. F10 suspends both and switches to the original field. Every successful transition settles active and saved views. Replacements own their pending meshes until every upload succeeds. The material owns the current mask and releases it on replacement or teardown. L selects a shader mode or diagnostic overlay.

### Buildings

[Buildings](BUILDINGS.md) describes the immutable layout paired with the parcel plan. The scene composes it after fitting terraces, shades pad contacts in the existing mask and uploads separate static batches in the same transaction. After sightline fitting, local parcel queries identify sheltered elevations. The [facade builder](../src/facades.cpp) divides each wall at floor boundaries, entrances and bays. It shares the roof and transition builder with the plain volumes. H switches between these resident meshes with unchanged contact, pose and seed. N and M select the terrace and preview layers, hiding the buildings and boundaries together. The field exposes the layout for both collision and drawing only when architecture is active. [Yards and stair edges](../src/boundaries.cpp) share one set of indexed batches between the two H settings. A segment stores its endpoints, base elevations, thickness, height and finish. The observer resolves each nearby solid in its site or segment frame. A sloping handrail has one continuous envelope, so the observer slides past its posts. Re-enabling a layer resettles both views before motion resumes.

[Street infrastructure](INFRASTRUCTURE.md) belongs to this layout. Once the lots, yards and stair edges are fixed, the district selects its lookout and the two quay paths. Both built scenes use these same openings. A display-free pass places vertical supports, attaches spans and indexes the shafts for contact. A final pass uses that index to leave openings in passage walls near supports. The site bins contain these walls before plant placement or walking begins. The coast reads the selected positions from the completed layout. Scene replacement uploads hardware and wire batches alongside both facade variants before publishing the new field. Failure leaves the previous district intact.

### Vegetation

After the utility network is fixed, `Field::build` adds [plant records and trunk bins](VEGETATION.md) to the same field. Only a visible built district can expose them. G changes this flag and resettles both views. The local meshes, regional woodland and contact texture join the pending scene before the swap. The foliage material owns a separate leaf texture across rebuilds. Normal movement queries nearby trunks without generating geometry or allocating a plant list.

### Graybox

`src/district.cpp` authors one location, not a layout generator. A piecewise linear height profile along Z descends 18 m over two inclines separated by a level cross street. Street slabs break at the same contours used for ground contact. Houses have level plinths embedded in the slope. The central 4.4 m road, offset side streets and a 2.2 m pedestrian cut meet the flat tram district. Two pairs of rails run east-west along a 12 m road with 3 m pavements. The skyline is outside the ±90 m playable bounds.

Construction helpers emit colored faces and solid bounds from the same measurements. Simulation receives a read-only span of boxes, not the mesh. Each solid is expanded by a 0.30 m square half-footprint and the eye-to-foot/head clearances. Motion splits into steps at most 0.30 m long, resolving X, Z and Y independently to slide along walls without skipping thin obstacles. When Z motion changes eye height, the solver checks the segment inside each expanded footprint. The monotone grade lets it bisect a vertical contact with a ledge or overhang. Ground height follows the continuous profile; there is no gravity, stair solver or rigid-body simulation. Plinths are solid, not walkable surfaces. Pitched roofs use enclosing boxes. Cables and near-flush track and paint details do not block travel.

## Coastal geography

[The coast](COAST.md) adds four stitched rings, a harbor batch and a static water sheet to the replacement transaction. `region.cpp` uses the constructed field after development. `waterfront.hpp` supplies the quay profile to geometry, contact and movement. Parcel searches return an empty span outside the detailed grid. Walking slides along the coping and flight extends over the channel. With buildings active, reset uses a reachable observation point selected during generation.

C switches the regional meshes, shaders and contact together without rebuilding. F10 always uses the original field alone. If a smaller comparison cannot accommodate the active or saved pose, the observer suspends both and resettles them on restoration. B and P rebuild with the chosen district layers. N and M reuse uploaded geometry.

## Rendering and diagnostics

`TerrainScene` builds four indexed terrain sections and, for the current road site, four indexed road and shoulder batches. It sets the camera, elevation range, mode and contour uniforms. `terrain.vert` passes world position and smooth normal to `terrain.frag`. Road batches use the tangent and two UV streams for corridor distances, paint and grading. Four normalized color bytes carry local street, lane and footway distances and signed passage offset. The expanded scene submits one additional indexed batch when stairs exist. F9 selects material views or overlays. Paths are depth-tested, while node and anchor markers use screen space. F7 draws depth-tested geographical markers only when enabled. The standalone terrain and graybox share 0.08–620 m clipping. The coast uses a single depth range to 11 km and draws a directional sky before the meshes. `SceneState` advances the water clock independently of rendering. The reference scene retains the original projection.

Building batches use the same indexed upload and replacement checks, with normals, two pattern coordinates and four colour bytes per vertex. The alpha byte selects a [finish](../src/finishes.inc) in [architecture.frag](../assets/shaders/architecture.frag). All finishes are opaque. Only the two built scenes load the architecture, vegetation and wire shaders. Hardware shares the opaque architecture material. Wire ribbons use tangent vectors in the normal stream, with side and radius in the pattern coordinates. After water, two-sided vegetation writes depth only for solid fragments. The renderer draws both sides of the wires with depth testing and alpha coverage. It restores depth writes and culling before diagnostics. Temporary vertex arrays live through upload, and each part keeps its 16-bit indices until teardown. Diagnostics count only submitted layers.

`src/scene.cpp` expands the authored faces into one static triangle mesh on startup. Only positions and byte colors are uploaded; temporary face and vertex storage is discarded. The CPU keeps the collision list. There is no per-frame mesh rebuilding, culling hierarchy or framebuffer readback. `BeginMode3D` uses 0.08–620 m clipping for the city. `reference.vert` supplies position and color for the graybox and reference. `district.frag` derives flat normals from position derivatives, combines ambient and directional light and blends toward the clear color with distance. Geometry is in world coordinates with an identity model transform.

The reference scene still renders the grid, positive RGB axes, rotating cube, sphere and cylinder. `src/scene_state.hpp` updates its angle independently of drawing. CMake stages GLSL 330 files beside each executable. It reads the ordered C++ finish names, checks their byte range and generates matching integer declarations in the packaged architecture shader. The terrain and architecture fragments also share the [masonry pattern](../assets/shaders/masonry.glsl). CMake also reads the track and rail offsets from [roads.hpp](../src/roads.hpp) for both rail markings in the terrain shader. Changing any of these inputs triggers reconfiguration. CMake inserts the common output transform into scene lighting and photo presentation. The scene uses a shared grain tile, [surface maps](MATERIALS.md) and a district light grid without changing the road vertex layout. The loader uses `GetApplicationDirectory`, checks files and rejects the built-in shader fallback.

Raylib binds material maps by slot. Terrain uses 0 and 1 for parcel and plant masks, 2 for grain, 3 for weather, 4 for the local light grid and 5 for shadow depth. Road scenes add asphalt on 6 and concrete on 10. Slots 7–9 are reserved for cubemaps. Architecture owns ceramic on 0, timber on 1 and paint on 6. It borrows concrete and the shared maps on 2–5. The scene validates required samplers, dimensions, format and mip counts during construction. District replacement keeps the tiles resident. Teardown detaches borrowed textures before unloading each owning material.

`src/diagnostics.hpp` owns pacing policy and a fixed 120-sample ring. F8 temporarily removes the 60 FPS cap and requests swap interval zero; leaving, timeout or focus loss restores the VSync preference and appropriate limit. F3 shows raylib FPS and wall intervals including waiting, with mean and nearest-rank p95 reset on limit changes. Terrain generation, mesh construction and upload submission use separate host elapsed timers. The road mesh timer includes development and plant placement. Building the local plant meshes, contact mask and woodland contributes to the total without a separate overlay timer. The regional timer covers the coast before woodland. The overlay does not time GPU execution. With F3 enabled, the nearest road lookup scans the graph for diagnostics only. Submitted mesh triangles do not count overlay work or measure GPU draw calls.

## Living scene and photography

The procedural district remains the authority for movement, contacts and render geometry.
`climate::System` samples the independent civil hour, selected seasonal day and real weather coordinate.
Regional weather is deterministic by seed and position. Terrain, architecture and actors sample
a shared weather texture in world coordinates. [Lighting](LIGHTING.md) describes the
shared material and cached directional-shadow contract.

`life::System` owns its route snapshots and deterministic actor journeys; `Renderer` owns their small
GPU meshes. Entity positions are independent of civil hour and shared with the audio listener.
[Life](LIFE.md) documents the movement/contacts limitations. The [transformation system](TRANSFORMATION.md)
maintains independent building identities, slows changes near the observer and updates only a small
architecture overlay confined to pre-existing conservative contact envelopes. It does not replace the street
graph or terrain.

The [soundscape](SOUND.md) owns an optional audio device, original ambient streams and event samples.
Sound and the visual simulation share weather and actor state. A missing backend does not prevent play.
A fixed-capacity emitter array avoids a per-frame heap allocation.

`photography::Camera` prepares shader programs on viewfinder entry. Compatible floating-point
targets are reused between shots and released on exit from the camera. The observer remains
still during exposure while scene clocks advance. Prepare the shadow cache before entering the
photo FBO to avoid nested raylib texture modes. The camera lends scene colour and depth to the actor renderer during capture.
Within the Actors pass, moving cars use the independent depth attachment on the RGBA32F integral
to resolve time-weighted coverage against the RGBA16F world. The camera adds the world once.
[Photography](PHOTOGRAPHY.md) describes the frame interval, weights and limitations. Preview and review apply the display curve after time normalization and ISO. No HUD or diagnostic labels enter the exposure.
The main thread owns a single CPU readback until a worker finishes publishing the image and
sidecar. [Photography](PHOTOGRAPHY.md) details integration and publication. The gallery loads
one saved PNG at a time.

`Progress` tracks notes and local architecture clocks for the active seed. A failed write keeps
that district resident through subsequent seed changes. A pending photograph also retains its
originating district until the result is known. Returning to a retained seed reuses the same
state. Retry runs after three active seconds and at seed changes. At most eight districts,
including the current one, can be held. A switch that would evict unfinished work is refused
before rebuilding terrain. Shutdown waits for export, applies any successful photograph marker,
then retries all pending writes. A failed final checkpoint produces a log error and a nonzero exit.
The previous valid files remain in place.

## Checks

CMake scopes C++26, warnings and optional sanitizers to project targets. The pinned raylib archive includes GLFW; Linux builds both Wayland and X11 by default. Raylib audio is enabled for the optional soundscape; automatic F12 screenshots remain disabled. The photographic camera owns its own explicit export workflow.

`tests/update.cpp` covers the reference update, benchmark policy and rolling statistics. `tests/exploration.cpp` checks movement, limits, collision, transitions and a complete downhill/return route without a window. `tests/terrain.cpp` covers analytic surfaces, seeds, geometry, launch arguments and movement across rebuilds. The routing, roads and road-surface tests check synthetic terrain against Dijkstra, topology, curved approaches, grade correction, partitioning and contact. The street tests exercise direction reversal, repeated graph splits, physical distances, stair geometry, contact and elevated views. `tests/parcels.cpp` covers region topology, deterministic sites, projected geometry, gates, collision and recovery of a saved pose. `tests/buildings.cpp` checks the layout, meshes, door approaches, oriented contact, repeatable utility networks, conductor attachments, clearance along rendered segments, pole sliding and aerial recovery. `tests/coast.cpp` exercises regional continuity, coverage, quay access and camera recovery. `tests/vegetation.cpp` checks stable placement, mesh bounds, survey distance limits, trunk contact and recovery. Separate `vegetation-metrics`, `road-metrics`, `street-metrics`, `parcel-metrics`, `building-metrics` and `coast-metrics` targets survey seeds. `tests/shelter.cpp` compares indexed precipitation and acoustic queries with a full scan of generated sites. `tests/progress.cpp` exercises failed writes, delayed photograph completion and recovery across seeds. The optional graphics tests read the back buffer across all eight scenes and check transformation uploads, actor lighting and photographed pixels. These tests catch missing assets and incorrect output. Visual judgment still requires inspection. See the [README](../README.md) for builds, manual validation and platform caveats.
