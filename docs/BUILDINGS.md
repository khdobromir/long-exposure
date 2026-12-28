# Buildings on the hillside

Use `--buildings --seed 42` to explore the district alone. The default [coastal scene](COAST.md) uses the same buildings. Press H to see the same sites as plain massing and again to restore their facades. N clears the buildings to reveal the terraces. M shows the full candidate volumes and returns to the previous layer. Only the architectural layer has building collision. F3 reports the nearest frontage, dimensions, door coordinates, storeys and roof, or the reason for an open site. L includes rejected land proposals. See the [controls](../README.md#controls) for the other comparisons.

## From plot to silhouette

[Composition](../src/buildings.cpp) uses the [parcel](PARCELS.md) as the unit of ownership. Each layout entry corresponds to the same site index and retains its stable ID, including at a deliberate view gap. Local X runs along the street and depth increases inland from the gate. Street orientation, entrance axis and foundation level come from the site.

Two useful precedents are the hierarchical, context-sensitive rules in [Müller et al.](https://www.peterwonka.net/Publications/pdfs/2006.SG.Mueller.ProceduralModelingOfBuildings.final.pdf) and the footprint-based roof construction in [Laycock and Day](https://www.sthu.org/misc/SKRW14/papers/LaycockDay_2003_AutomaticallyGeneratingRoofModelsBuildingFootprints.pdf). These terraces already supply rectangles. A small set of typed rules can fit a base and upper volume, then roof each exposed part directly. This avoids a grammar interpreter and a general polygon skeleton.

The street class, corner exposure, use, width, depth and landing access constrain the family. A 55 m neighbourhood sample biases age and siding. Separate variation channels keyed by seed and site keep material changes independent of shape. Contemporary commerce breaks ties with the previous nearby frontage on the same side of an edge. Corners favour a taller profile. The upper volume may step back on one or two sides or project over a recessed ground floor.

| Family | Floors | Form | Seed 42 |
| --- | ---: | --- | ---: |
| Older house | 1–2 | Warm base, broad pitched eaves, occasional lower apron | 58 |
| Contemporary house | 1–2 | Pale walls, flat, shed or gable roof | 33 |
| Hillside house | 1–3 | Narrow pad, low roofs at landings, stepped upper floor | 75 |
| Row shop | 2–3 | Wide opening, shallow gable or parapet | 44 |
| Contemporary commerce | 2–5 | Recessed floor edges, flat roof | 48 |
| Apartments | 3–6 | Broad mixed-use site, deep floor recesses and roof access | 9 |

Residential floor heights are 2.72–3.15 m. Shop and apartment ground floors rise 3.34–4.02 m. A concrete plinth starts at platform elevation. The door panel interrupts the plinth on the gate axis. Doors are closed and noninteractive.

### Framing a descent

The layout checks the overlook centre, the longest stair near its top and partway down, a high junction and the overlook rim. For each viewpoint it tries 41 low targets from the middle of the plain outwards. A sampled ground test discards already hidden directions. Segment clipping against oriented solids finds likely obstructions. A trial can shorten the rear, narrow one side or remove one floor. Each change costs one unit of the viewpoint budget, an open site costs three. The entire direction must fit the remaining budget to accept a trial. Apartments, corners, stair landings and the tram strip are protected from vacancy. The small budgets preserve enclosed places.

F3 shows the final rim count with conservative solid bounds. The survey below intersects actual roof triangles and may see more. Neither test asserts a water view. The [coastal check](COAST.md#visibility-and-checks) targets the water directly.

## Reading a street

On seed 42, look along local +X from (22, −69) at the timber frontage above the steps. Compare it with the narrow shed roof near (−152, −3). On the western staircase, turn toward the balcony at (−82, 14), then look downhill over the tiled roofs. At (13, −177) the avenue has shop windows, awnings and a gap looking out to the water. Coordinates are X and Z in metres.

[Facades](../src/facades.cpp) use a shared building palette. Frame metal, timber, cladding, shutters, rails, glazing and sign motifs come from independent site channels. Window treatments and equipment use the elevation, floor and bay. Varying a window leaves neighbouring buildings and the original sightline trials alone.

Each wall has a horizontal axis and an outward normal. The ground floor reserves the gate axis for a closed door with a 19 cm recess, a threshold and jambs. Remaining spans are divided at a family-specific pitch. A narrow remnant stays solid. A wide living-room opening can have several sliding panes. Wall panels stop at the reveal, with four returns to the backing. Windows sit 10.5 cm inside the wall and shop displays sit 15 cm inside. Older houses pair deep eaves with timber boards, lattice doors, guards and shutters. Contemporary houses use more asymmetric openings, frosted utility windows and contrasting panels.

Three probes per side and rear wall query nearby lots 2.8 m out. A close neighbour rising more than a metre above the pad favours small service windows on the first two storeys. Exposed walls can have full glazing and shops can turn a corner. These probes approximate enclosure. They do not model detailed occlusion by retaining walls. Side walls can also carry downpipes and shallow condenser boxes.

Houses can have a balcony on the first upper floor if the gate and entrance canopy are clear and there is no wraparound lower eave. The balcony projects 0.68–1.13 m from the wall, with a matching sliding door, slab and open or solid guard. Apartment modules repeat at roughly 3.35 m intervals in the existing 0.86 m recess, with concrete slabs and privacy dividers. Office floors have shallower recesses. Older shops can be shuttered or have sloping awnings. Hanging signs, fascia panels and awnings share an accent. Four geometric emblems give the shops identities without lettering.

## Geometry and contact

[Mesh construction](../src/building_mesh.cpp) emits stair enclosures, parapet wells, gable ends, ridges, fascia, exposed undersides and entrance canopies. The long dimension usually sets the ridge. Short hips retain a ridge even on square plans. Sloped roofs have 0.16 m vertical thickness. Chamfered ridge and hip caps fit within the original height. Metal seams or overlapping courses of curved tiles follow each slope. Flat roofs can carry equipment behind the parapet and an access door on the stair enclosure. Available pad clearance limits the eaves. Compatible ground and upper rectangles leave only the exposed ledge or soffit to close between floors. A small contact gradient uses the spare alpha channel of the existing land mask. Wall shading follows the top edge of each storey.

The field shares a read-only layout. The renderer owns separate static indexed batches for detailed buildings, massing and previews and draws at most one layer over terraces. A face that would exceed 16-bit indexing starts another batch. Generation, shading and mesh extraction run on replacement. Movement uses the existing local parcel bins.

[Architecture shading](../assets/shaders/architecture.frag) distinguishes plaster, concrete, timber, siding, trim, tile, metal, fabric, glass and equipment in one draw pass. Opaque glass blends a dark backing with a view-dependent sky and a simplified skyline. Sliding divisions, blinds and curtains are surface patterns. Repeated lines fade with their screen footprint. There are no interiors, actual reflected buildings or cast shadows. Fine edges can still shimmer in the distance. The meshes stay fixed at all viewing distances.

[Walking](../src/exploration.cpp) resolves a 0.30 m disc against oriented bases and retaining edges in steps up to 0.14 m. Canopies and projections clear a standing observer. Flight tests vertical clearance against the base, upper volume, canopies, balcony, awning, hanging sign, roof and access volume. H keeps the detailed bounds in both views. The walking disc absorbs shallow trim and equipment without extra obstacles. Slopes, parapet wells and recessed upper bands have conservative outer bounds. Switching layers or replacing a scene resolves the walking pose and lifts an aerial camera clear of newly occupied space.

## Survey

Build [building-metrics](../tests/building_metrics.cpp) in Release using the [README commands](../README.md#graphics-checks-and-limitations). The optional bounds are inclusive and default to 24 and 55. Invalid arguments return 2. A failed district returns 1. Audits check the parcel ID, oriented extents including projections, protected land, platform support, other approaches and structures, gate alignment, floor-relative glazing, balcony doors and clearance, mesh indexing, winding, top height and projected roof area. A simulated observer walks to each door from the street and back. The separate [parcel survey](PARCELS.md#survey-results) checks the underlying gates, retaining edges and routes.

Seeds 0–135 and 300–311 produced 39,515 buildings on 40,110 sites. The remaining 595 were view gaps. All 148 districts passed. Repeating 8, 22, 42, 111, 122, 305 and 311 reproduced every non-timing column. These results cover a finite sample in one build environment.

| Measure | Seed 42 | District mean |
| --- | ---: | ---: |
| Buildings | 267 | 266.99 |
| West / east / lower | 97 / 74 / 96 | 91.92 / 78.18 / 96.89 |
| Flat / gable / hip / shed | 87 / 93 / 59 / 28 | 91.30 / 101.99 / 46.21 / 27.49 |
| One through six storeys | 41 / 167 / 29 / 22 / 6 / 2 | 45.49 / 159.57 / 32.86 / 19.71 / 8.20 / 1.16 |
| Footprint area | 9,811 m² | 10,265 m² |
| Private area covered | 44.16% | 45.10% |
| Frontage, all routes / tram | 15.73% / 48.37% | 16.09% / 49.69% |
| Mean / p95 height above pad | 8.17 / 14.88 m | 8.19 / 15.45 m |

Coverage uses ground floors and all private land including gardens and gaps. Frontage sums base widths over twice the corresponding route length. The lower district starts at Z below −125 m. The other sites split at X = 0. Seed 22 has 347 buildings and 311 has 194. The eastern spur can be sparsely built.

### Sightlines

From 1.65 m above walking grade, cast towards X = −200 to 200 m in 10 m steps at Z = −165 m. Ground and preview checks use 499 intermediate samples. Architectural hits use actual triangles behind a bounds test. The low target is at Y = 2 m, the elevated one at 20 m. Sky uses an upward slope of 0.27. A partial opening admits the elevated ray while blocking the low one. Near counts low directions with clear ground and a building hit within 15 m. Layers counts directions where a vertical fan sees roof surfaces of two or more distinct buildings first. The fan includes both targets and six steeper downward rays.

| Seed 42, directions out of 41 | Terraces | Preview | Built | Elevated | Sky | Near | Layers |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Rim | 41 | 7 | 7 | 24 | 41 | 0 | 0 |
| Centre | 11 | 2 | 2 | 25 | 41 | 0 | 0 |
| Long descent | 41 | 6 | 7 | 31 | 41 | 7 | 1 |
| Intermediate landing | 41 | 4 | 6 | 31 | 41 | 0 | 3 |

The survey follows the longest stair in each district. The mean rim count rose from 6.53 with previews to 10.34 with detailed buildings. The [terrain and terrace limits](PARCELS.md) still matter. Seeds 8, 20, 41, 122 and 301 have no clear low targets from the centre even with bare terraces. A clear ray describes a direction through this district only.

### Cost

The Release survey generated both layers on replacement. The detailed meshes ranged from 284,728 to 455,964 triangles in 9–14 indexed batches. On 42 the detailed layer uses 722,288 vertices and 359,440 triangles in 12 batches, about 26.9 MiB of arrays. The resident comparison adds 42,512 vertices and 21,104 triangles in one batch. The layout adds 39,200 bytes. These counts exclude allocator overhead and driver storage.

On a Ryzen 5 7430U, complete coastal CPU generation over the same 148 seeds averaged 472.13 ms with p95 508.88 ms. Architecture took 53.63 ms on average, including layout, pad shading and both meshes. These times exclude upload and validation. Synchronous changes can interrupt movement.

On the integrated Radeon, a focused 1920 × 1080 Release run used native Wayland, Mesa 26.3.3, the statistics overlay, VSync requested and the 60 FPS limiter. Times below are milliseconds. Intervals include presentation and sleep. CPU is main-thread time. Scene GPU uses an OpenGL elapsed query. Architecture GPU uses timestamps around the building batches. Both exclude the overlay.

| View | Frames | Mean interval | p95 | CPU | Scene GPU | Architecture GPU |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Close entrance | 240 | 16.77 | 17.04 | 0.67 | 3.20 | 1.28 |
| House row | 240 | 16.79 | 17.09 | 0.74 | 2.66 | 1.08 |
| Apartments | 240 | 16.76 | 17.01 | 0.68 | 2.67 | 1.14 |
| Roofscape | 240 | 16.76 | 16.82 | 0.68 | 4.71 | 1.16 |
| Avenue | 240 | 16.78 | 17.07 | 0.66 | 3.59 | 1.06 |
| Local street | 240 | 16.76 | 17.04 | 0.65 | 3.79 | 0.92 |
| Stair ascent | 723 | 16.77 | 17.06 | 0.69 | 3.27 | 0.93 |
| Stair descent | 723 | 16.77 | 17.05 | 0.69 | 4.49 | 1.06 |
| Promenade | 240 | 16.78 | 17.07 | 0.69 | 2.63 | 0.88 |
| Lookout | 240 | 16.76 | 17.02 | 0.68 | 3.83 | 0.98 |
| Flight | 240 | 16.75 | 16.84 | 0.66 | 3.97 | 0.79 |
| Low over water | 240 | 16.75 | 16.84 | 0.62 | 3.79 | 0.78 |
| Regional panorama | 240 | 16.75 | 16.78 | 0.64 | 3.81 | 0.81 |
| All exploration | 4,086 | 16.77 | 17.05 | 0.68 | 3.64 | 0.99 |
| Original nine routes | 3,126 | 16.77 | 17.05 | 0.67 | 3.75 | 0.94 |

The last row excludes the first four pans for comparison with the [plain massing run](COAST.md#cost). Mean scene GPU time on those routes rose from 2.92 to 3.75 ms. Peak visible process RSS including driver allocations rose from about 172 to 204.5 MiB. Four separate frames with seed changes averaged 433.85 ms. A capped run cannot establish maximum throughput.
