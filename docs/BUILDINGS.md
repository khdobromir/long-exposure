# Buildings on the hillside

Use `--buildings --seed 42` to explore the district alone. The default [coastal scene](COAST.md) uses the same buildings. Press H to see the same sites as plain massing and again to restore their facades. Both H views keep [street infrastructure](INFRASTRUCTURE.md), including the service brackets on upper walls. N clears the entire built layer to reveal the terraces. M shows the full candidate volumes and returns to the previous layer. Only the architectural layer has building collision. F3 reports the nearest frontage, dimensions, door coordinates, storeys and roof, or the reason for an open site. L includes rejected land proposals. See the [controls](../README.md#controls) for the other comparisons.

## From plot to silhouette

[Composition](../src/buildings.cpp) uses the [parcel](PARCELS.md) as the unit of ownership. Each layout entry corresponds to the same site index and retains its stable ID, including at a deliberate view gap. Local X runs along the street and depth increases inland from the gate. Street orientation, entrance axis and foundation level come from the site.

Two useful precedents are the hierarchical, context-sensitive rules in [Müller et al.](https://www.peterwonka.net/Publications/pdfs/2006.SG.Mueller.ProceduralModelingOfBuildings.final.pdf) and the footprint-based roof construction in [Laycock and Day](https://www.sthu.org/misc/SKRW14/papers/LaycockDay_2003_AutomaticallyGeneratingRoofModelsBuildingFootprints.pdf). These terraces already supply rectangles. A small set of typed rules can fit a base and upper volume, then roof each exposed part directly. This avoids a grammar interpreter and a general polygon skeleton.

The street class, corner exposure, use, width, depth and landing access constrain the family. A 55 m neighbourhood sample biases age and siding. Separate variation channels keyed by seed and site keep material changes independent of shape. Contemporary commerce breaks ties with the previous nearby frontage on the same side of an edge. Corners favour a taller profile. The upper volume may step back on one or two sides or project over a recessed ground floor.

| Family | Floors | Form | Seed 42 |
| --- | ---: | --- | ---: |
| Older house | 1–2 | Warm base, broad pitched eaves, occasional lower apron | 60 |
| Contemporary house | 1–2 | Pale walls, flat, shed or gable roof | 32 |
| Hillside house | 1–3 | Narrow pad, low roofs at landings, stepped upper floor | 75 |
| Row shop | 2–3 | Wide opening, shallow gable or parapet | 44 |
| Contemporary commerce | 2–5 | Recessed floor edges, flat roof | 48 |
| Apartments | 3–6 | Broad mixed-use site, deep floor recesses and roof access | 9 |

Residential floor heights are 2.72–3.15 m. Shop and apartment ground floors rise 3.34–4.02 m. A concrete plinth starts at platform elevation. The door panel interrupts the plinth on the gate axis. Doors are closed and noninteractive.

### Framing a descent

The layout checks the overlook centre, the longest stair near its top and partway down, a high junction and the overlook rim. For each viewpoint it tries 41 low targets from the middle of the plain outwards. A sampled ground test discards already hidden directions. Segment clipping against oriented solids finds likely obstructions. A trial can shorten the rear, narrow one side or remove one floor. Each change costs one unit of the viewpoint budget, an open site costs three. The entire direction must fit the remaining budget to accept a trial. Apartments, corners, stair landings and the tram strip are protected from vacancy. The small budgets preserve enclosed places.

F3 shows the rim count from the original massing trials with conservative solid bounds. The survey below intersects actual roof triangles and may see more. Neither test asserts a water view. The [coastal check](COAST.md#visibility-and-checks) targets the water directly.

## Reading a street

On seed 42, look along local +X from (22, −69) at the timber frontage above the steps. Compare it with the narrow shed roof near (−152, −3). On the western staircase, turn toward the balcony at (−82, 14), then look downhill over the tiled roofs. At (13, −177) the avenue has shop windows, awnings and a gap looking out to the water. Coordinates are X and Z in metres.

[Facades](../src/facades.cpp) use a shared building palette. Frame metal, timber, cladding, shutters, rails, glazing and sign motifs come from independent site channels. Window treatments and equipment use the elevation, floor and bay. Varying a window leaves neighbouring buildings and the original sightline trials alone.

Each wall has a horizontal axis and an outward normal. The ground floor reserves the gate axis for a closed door with a 19 cm recess, a threshold and jambs. Remaining spans are divided at a family-specific pitch. A narrow remnant stays solid. A wide living-room opening can have several sliding panes. Wall panels stop at the reveal, with four returns to the backing. Windows sit 10.5 cm inside the wall and shop displays sit 15 cm inside. Older houses pair deep eaves with timber boards, lattice doors, guards and shutters. Contemporary houses use more asymmetric openings, frosted utility windows and contrasting panels.

Three probes per side and rear wall query nearby lots 2.8 m out. A close neighbour rising more than a metre above the pad favours small service windows on the first two storeys. Exposed walls can have full glazing and shops can turn a corner. These probes approximate enclosure. They do not model detailed occlusion by retaining walls. Side walls can also carry downpipes and shallow condenser boxes.

Houses can have a balcony on the first upper floor if the gate and entrance canopy are clear and there is no wraparound lower eave. The balcony projects 0.68–1.13 m from the wall, with a matching sliding door, slab and open or solid guard. Apartment modules repeat at roughly 3.35 m intervals in the existing 0.86 m recess, with concrete slabs and privacy dividers. Office floors have shallower recesses. Older shops can be shuttered or have sloping awnings. Hanging signs, fascia panels and awnings share an accent. Four geometric emblems give the shops identities without lettering.

### Yards and landings

[Garden planting](VEGETATION.md) follows the final house, gate, boundary and utility layout. Only the owning site may place plants on its pad. Garden choices leave view gaps, entrances and the path from gate to door clear.

[Frontages](../src/boundaries.cpp) use the fitted pad, entrance, family and a stable site identity. The gate stays open. Short returns can follow a side passage when there is room beside the house. Local checks protect nearby approaches and give the lower site ID priority along a shared side. High cuts and gardens favour longer returns. Shops and apartment doors face open aprons. View gaps and ungraded banks remain open.

Each stair edge follows the actual flights and level landings. Bank height and a stable position sample choose between a low sill, a capped wall and a rail. The side facing an entrance breaks at the landing. A pair of short stone returns can continue from there to the gate. The original walking line, stair contact and gate widths stay fixed.

After massing, two views along the longest stair project a band toward the channel. The generator compares its height at nearby corners with optional balconies, downpipes and private walls. It can omit a projection, lower a screen or use an open guard above a drop. The approximation does not guarantee visibility. Both surveys test mesh triangles including the gaps between rail bars. The contact model instead treats each rail as a continuous barrier in walking and flight. At a stair entrance the short masonry returns reach the outer faces of the actual guards. The clear gap follows the gate width. H retains the boundaries. N and M hide them and disable their contact.

Along a 1.9 m pedestrian shortcut, the generator probes for an occupied plot 1.8 or 3.8 m beyond each proposed wall. This also finds side gardens of houses facing a different street. It leaves at least the adjoining half-width plus 1.55 m clear at the ends and skips gates, utility supports, open plots and the front of a business. Where both walls fit, their inside faces are 2.17 m apart. It samples the finished ground every 32 cm and splits runs at a change of owner, a rise or fall over 42 cm or a length of 4 m. Taller screens suit older and hillside houses. Blockwork sits lower beside modern homes. Sightlines to the channel can lower or omit a section.

The flight below a garden entrance can gain a higher solid edge where the bank and both stair views allow it. Screen plinths extend 43 cm below the sampled base. Some taller gate walls carry a small enamel mailbox within the walking disc's stand-off from the wall. Selected open shops have a three-panel curtain inside the doorway. These details use existing boundary and facade batches.

Along the tram or at a corner, commercial buildings can fill 65–88% of the recess under an upper floor. Hillside houses on pedestrian routes use the same rule. The ground floor is fitted after roof and height trials, inside the existing upper outline. This brings entrances closer without changing which distant houses keep an upper storey. After the first full mesh, the builder reserves space for the next 65,536 vertices at a time. Single-house visibility queries keep their small buffers.

## Geometry and contact

[Mesh construction](../src/building_mesh.cpp) emits stair enclosures, parapet wells, gable ends, ridges, fascia, exposed undersides and entrance canopies. The long dimension usually sets the ridge. Short hips retain a ridge even on square plans. Sloped roofs have 0.16 m vertical thickness. Chamfered ridge and hip caps fit within the original height. Metal seams or overlapping courses of curved tiles follow each slope. Flat roofs can carry equipment behind the parapet and an access door on the stair enclosure. Available pad clearance limits the eaves. Compatible ground and upper rectangles leave only the exposed ledge or soffit to close between floors. A small contact gradient uses the spare alpha channel of the existing land mask. Wall shading follows the top edge of each storey.

The field shares a read-only layout. The renderer owns separate static indexed batches for detailed buildings, massing and previews and draws at most one layer over terraces. A face that would exceed 16-bit indexing starts another batch. Generation, shading and mesh extraction run on replacement. Movement uses the existing local parcel bins.

[Architecture shading](../assets/shaders/architecture.frag) distinguishes plaster, concrete, timber, siding, trim, tile, metal, fabric, glass and equipment in one draw pass. Opaque glass blends a dark backing with a view-dependent sky and a simplified skyline. Sliding divisions, blinds and curtains are surface patterns. Repeated lines fade with their screen footprint. The glass suggests interiors and distant reflections without modelling rooms or tracing reflections. [Surface maps](MATERIALS.md) follow the board and roof axes. The [shadow atlas](LIGHTING.md#directional-shadows) uses the geometric surface for receiver bias. Fine edges can still shimmer in the distance. The meshes stay fixed at all viewing distances.

[Walking](../src/exploration.cpp) resolves a 0.30 m disc against oriented bases, retaining edges, property walls and stair guards in steps up to 0.14 m. Canopies and projections clear a standing observer. Flight tests vertical clearance against the base, upper volume, canopies, balcony, awning, hanging sign, roof, access volume and solid boundaries. H keeps the detailed bounds in both views. The walking disc absorbs shallow trim and equipment without extra obstacles. Slopes, parapet wells and recessed upper bands have conservative outer bounds. Switching layers or replacing a scene resolves the walking pose and lifts an aerial camera clear of newly occupied space.

## Survey

Build [building-metrics](../tests/building_metrics.cpp) in Release using the [README commands](../README.md#graphics-checks-and-limitations). The optional bounds are inclusive and default to 24 and 55. Invalid arguments return 2. A failed district returns 1. Audits check the parcel ID, oriented extents including projections, protected land, platform support, other approaches and structures, gate alignment, floor-relative glazing, balcony doors and clearance, mesh indexing, winding, top height and projected roof area. A simulated observer walks to each door from the street and back. The separate [parcel survey](PARCELS.md#survey-results) checks the underlying gates, retaining edges and routes.

Seeds 0–135 and 300–311 produced 39,459 buildings on 40,052 sites. The remaining 593 were view gaps. All 148 districts passed. Repeating seeds 8, 22, 29, 42, 67, 122 and 305 reproduced every non-timing column. These results cover a finite sample in one build environment.

| Measure | Seed 42 | District mean |
| --- | ---: | ---: |
| Buildings | 268 | 266.61 |
| West / east / lower | 97 / 75 / 96 | 91.61 / 78.14 / 96.86 |
| Flat / gable / hip / shed | 89 / 92 / 62 / 25 | 91.35 / 101.74 / 46.03 / 27.49 |
| One through six storeys | 41 / 168 / 29 / 22 / 6 / 2 | 45.30 / 159.41 / 32.84 / 19.70 / 8.20 / 1.16 |
| Footprint area | 9,747 m² | 10,274 m² |
| Private area covered | 43.98% | 45.11% |
| Frontage, all routes / tram | 15.72% / 48.37% | 16.08% / 49.69% |
| Mean / p95 height above pad | 8.16 / 14.88 m | 8.19 / 15.46 m |

Coverage uses ground floors and all private land including gardens and gaps. Frontage sums base widths over twice the corresponding route length. The lower district starts at Z below −125 m. The other sites split at X = 0. Seed 22 has 347 buildings and 311 has 195. The eastern spur can be sparsely built.

### Sightlines

From 1.65 m above walking grade, cast towards X = −200 to 200 m in 10 m steps at Z = −165 m. Ground and preview checks use 499 intermediate samples. Architectural hits use actual triangles behind a bounds test. The built case also tests local plant triangles with leaf coverage, street hardware and individual [wire envelopes](INFRASTRUCTURE.md#photographic-openings). The low target is at Y = 2 m, the elevated one at 20 m. Sky uses an upward slope of 0.27. A partial opening admits the elevated ray while blocking the low one. Near counts low directions with clear ground and an obstruction within 15 m. Layers counts directions where a vertical fan sees roof surfaces of two or more distinct buildings first. The fan includes both targets and six steeper downward rays.

| Seed 42, directions out of 41 | Terraces | Preview | Built | Elevated | Sky | Near | Layers |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Rim | 41 | 7 | 7 | 24 | 41 | 0 | 0 |
| Centre | 11 | 2 | 1 | 25 | 41 | 0 | 0 |
| Long descent | 41 | 6 | 6 | 30 | 41 | 7 | 1 |
| Intermediate landing | 41 | 4 | 3 | 30 | 40 | 0 | 2 |

The survey follows the longest stair in each district. The mean rim count rose from 6.54 with previews to 8.99 with buildings and utilities. The same buildings with property boundaries alone admitted 10.36. These low targets sit on the plain in front of the tram avenue. The [water survey](COAST.md#visibility-and-checks) looks further downhill and uses its own landing station. The [terrain and terrace limits](PARCELS.md) still matter. Twelve seeds, including 8, 20, 41, 122 and 301, have no clear low targets from the centre even with bare terraces. A clear ray describes a direction through this district only.

With street equipment, eleven viewpoints lost their last sampled low target. These were the centres on seeds 30, 31, 64, 77, 94 and 303, descents on 17, 76 and 134, and intermediate landings on 51 and 134. All retained elevated directions. On seed 134 the same pole intercepts a sightline from both stair positions. A lower bundle crosses another landing direction about 29 m away. On seed 42 the three lost landing directions meet pole assemblies 141–245 m away. The rooftops and channel remain visible between the lines.

Across 148 districts, the initial planting pass preserved every low, elevated and sky count. The sums of directions with at least two visible roofs changed from 12 to 9 at the centre, 205 to 123 at the rim, 475 to 383 on the descent and 484 to 401 on the landing. A branch or shrub can cover one roof on a steeper ray while both main targets remain visible. Seed 42 retained all four roof counts.

With the closer frontages, stepped passage walls and revised planting, the same 39,459 buildings and 593 gaps remain. Ground-floor area across the survey rose by 0.63% within the existing upper outlines. On seed 42 the increase was 100.76 m², with no change to the table above. Across all four views and 148 seeds, low openings went from 2,955 to 2,918 and elevated openings from 19,190 to 19,188. Every view with a low or elevated opening retained at least one of the same kind. The two lost elevated directions meet a nearby house on seed 97. Sky, water and shore counts held at every measured origin. Near obstructions rose from 1,798 to 1,803. Multiple roof directions fell from 916 to 902, including two rim rays on seed 48 that meet foreground planting.

### Cost

The figures below describe the district with boundaries before overhead utilities. The current survey includes hardware and wire batches in the detailed counts. See [street infrastructure costs](INFRASTRUCTURE.md#cost) for the district with utilities and [vegetation costs](VEGETATION.md#cost) for the complete scene.

The detailed layer including yard walls and stair guards ranged from 302,750 to 487,738 triangles in 10–16 indexed batches. On seed 42 it uses 778,576 vertices and 387,526 triangles in 13 batches, about 28.9 MiB of arrays. One shared batch supplies 27,908 of those triangles. The resident H comparison adds 42,684 vertices and 21,188 triangles in one further batch. Layout storage is about 196 KiB. These estimates exclude driver and allocator overhead.

On a Ryzen 5 7430U, a warmed Release run over the same 148 seeds averaged 479.18 ms for complete coastal CPU generation, with a median of 476.15 ms and p95 of 516.44 ms. Architecture averaged 58.31 ms including layout, pad shading, both building meshes and boundaries. Regional generation averaged 128.55 ms. These measurements exclude upload and audits. The slowest seed was 305 at 698.25 ms. In all, 24 seeds exceeded 500 ms. Power management matters. Two runs starting with little or no warm-up on battery averaged 499.68 and 495.64 ms.

The table reports visible, focused 1920 × 1080 Release measurements on battery under native Wayland with integrated Radeon graphics, Mesa 26.3.3, the statistics overlay, VSync requested and the 60 FPS limiter. Times are milliseconds. Intervals include presentation and sleep. CPU measures main-thread work. An OpenGL elapsed query covers the scene. Timestamps isolate the architecture draws including shared boundaries. Both GPU measurements exclude the overlay.

| View | Frames | Mean interval | p95 | CPU | Scene GPU | Architecture GPU |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Close entrance | 240 | 16.83 | 17.09 | 1.16 | 6.45 | 2.56 |
| House row | 240 | 16.84 | 17.09 | 1.16 | 4.86 | 2.04 |
| Apartments | 240 | 16.81 | 17.04 | 1.12 | 4.82 | 2.19 |
| Roofscape | 240 | 16.80 | 16.99 | 1.14 | 9.92 | 1.89 |
| Avenue | 240 | 16.83 | 17.02 | 1.14 | 7.28 | 1.77 |
| Local street | 240 | 16.80 | 17.00 | 1.07 | 7.91 | 1.60 |
| Stair ascent | 721 | 16.82 | 17.05 | 1.13 | 6.67 | 1.76 |
| Stair descent | 722 | 16.80 | 16.98 | 1.13 | 9.85 | 1.95 |
| Promenade | 240 | 16.86 | 17.11 | 1.14 | 4.70 | 1.46 |
| Lookout | 240 | 16.81 | 17.03 | 1.12 | 7.33 | 1.36 |
| Flight | 240 | 16.82 | 17.05 | 1.14 | 8.02 | 1.26 |
| Low over water | 240 | 16.81 | 17.05 | 1.12 | 7.87 | 1.26 |
| Regional panorama | 240 | 16.82 | 17.03 | 1.13 | 7.76 | 1.26 |
| All exploration | 4,083 | 16.82 | 17.05 | 1.13 | 7.44 | 1.75 |
| Original nine routes | 3,123 | 16.82 | 17.04 | 1.13 | 7.73 | 1.62 |

The last row excludes the first four pans. On the same nine routes in the same battery session, the previous detailed district averaged 16.82 ms per frame, 1.13 ms CPU and 7.36 ms scene GPU. The new scene submits 1,048,011 triangles in 32 mesh draws on seed 42, up from 1,019,737 in 31. Peak visible process RSS including driver storage rose from 199.8 to 205.8 MiB. No ordinary frame exceeded 20 ms in either run. A capped run cannot establish maximum throughput.

Synchronous replacement interrupts movement. Four visible seed-change frames averaged 723.09 ms. A separate set of twelve warmed replacements in a hidden window averaged 477.06 ms to return, including 8.38 ms for upload submission. The seed mix, power state and measurement boundaries differ.
