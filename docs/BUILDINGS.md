# Buildings on the hillside

Use `--buildings --seed 42` to explore the district alone. The default [coastal scene](COAST.md) uses the same buildings. N clears the buildings to reveal the terraces. M shows the full candidate volumes and returns to the previous layer. Only the architectural layer has building collision. F3 reports the nearest frontage, dimensions, door coordinates, storeys and roof, or the reason for an open site. L includes rejected land proposals. See the [controls](../README.md#controls) for the other comparisons.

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

F3 shows the final rim count with conservative solid bounds. The survey below intersects actual roof triangles and may see more. Neither test asserts a water view. The district ends at the lower plain.

## Geometry and contact

[Mesh construction](../src/building_mesh.cpp) emits stair enclosures, parapet wells, gable ends, ridges, fascia, exposed undersides and entrance canopies. The long dimension usually sets the ridge. Short hips retain a ridge even on square plans. Sloped roofs have 0.16 m vertical thickness. Available pad clearance limits the eaves. Compatible ground and upper rectangles leave only the exposed ledge or soffit to close between floors. A small contact gradient uses the spare alpha channel of the existing land mask. Wall shading follows the top edge of each storey.

The field shares a read-only layout. The renderer owns separate static indexed batches for buildings and previews and draws at most one layer over terraces. A face that would exceed 16-bit indexing starts another batch. Generation, shading and mesh extraction run on replacement. Movement uses the existing local parcel bins.

[Walking](../src/exploration.cpp) resolves a 0.30 m disc against oriented bases and retaining edges in steps up to 0.14 m. Canopies and projections clear a standing observer. Flight tests vertical clearance against the base, upper volume, canopies, roof and access volume. Slopes, parapet wells and recessed upper bands have conservative outer bounds. Switching layers or replacing a scene resolves the walking pose and lifts an aerial camera clear of newly occupied space.

## Survey

Build [building-metrics](../tests/building_metrics.cpp) in Release using the [README commands](../README.md#graphics-checks-and-limitations). The optional bounds are inclusive and default to 24 and 55. Invalid arguments return 2. A failed district returns 1. Audits check the parcel ID, oriented extents including projections, protected land, platform support, other approaches and structures, mesh indexing, winding, top height and projected roof area. A simulated observer walks to each door from the street and back. The separate [parcel survey](PARCELS.md#survey-results) checks the underlying gates, retaining edges and routes.

Seeds 0–135 and 300–311 produced 39,515 buildings on 40,110 sites. The remaining 595 were view gaps. All 148 districts passed. Repeating 8, 20, 41, 42, 111, 122, 301 and 311 reproduced every non-timing column. These results cover a finite sample in one build environment.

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
| Rim | 41 | 7 | 8 | 25 | 41 | 0 | 1 |
| Centre | 11 | 2 | 2 | 25 | 41 | 0 | 0 |
| Western bend | 38 | 3 | 4 | 26 | 41 | 8 | 0 |
| Long descent | 41 | 6 | 7 | 32 | 41 | 5 | 0 |
| Intermediate landing | 41 | 4 | 6 | 31 | 41 | 0 | 4 |
| Oblique junction | 12 | 0 | 0 | 6 | 21 | 6 | 0 |

The survey follows the longest stair in each district. The bend and junction above are additional samples at (−112, 56) and (25, −9). Across the six western landings downhill on 42, the elevated count changes from 23 to 25, 28, 31, 23 and 28. The first landing loses one low opening against the preview. At the junction, nearby houses keep the street enclosed.

Across the survey the mean rim count rose from 6.53 with previews to 10.51 with buildings. The [existing terrain and terrace limits](PARCELS.md) still matter. Seeds 8, 20, 41, 122 and 301 have no clear low targets from the centre even with bare terraces. On 122 moving four metres east from the rim increases the built count from two to six. A clear ray describes a direction through this district only.

### Cost

On a Ryzen 5 7430U with integrated Radeon graphics, the 148 Release builds averaged 297.07 ms of CPU generation through mesh extraction, including 9.60 ms for architecture. This excludes validation and GPU upload. Seed 305 took 508.31 ms. Six separate replacements of 305 averaged 500.62 ms including 335.38 ms for primary generation. In a separate sequence of 48 hidden replacements the mean was 286.63 ms, including 2.96 ms of upload submission. Seed and network changes are synchronous and can interrupt movement.

Every surveyed district fit a single additional indexed batch. On 42 it contains 42,512 vertices and 21,104 triangles, about 1.83 MB of array data. The layout adds 32,672 bytes. These counts exclude allocator overhead and driver storage.

A visible, focused 1920 × 1080 Release run on native Wayland with Mesa 26.3.3, the statistics overlay, VSync requested and the 60 FPS limiter gave the following timings. Scene GPU time uses OpenGL elapsed queries around the scene draw. Frame intervals include presentation and sleep.

| Route | Frames | Mean interval | p95 | Mean scene GPU |
| --- | ---: | ---: | ---: | ---: |
| Walking, wall and entry | 875 | 16.75 ms | 16.80 ms | 1.73 ms |
| Western stairs both ways | 2,886 | 16.76 ms | 16.98 ms | 1.99 ms |
| Flight | 240 | 16.76 ms | 17.00 ms | 1.70 ms |
| Four seed changes | 4 | 277.79 ms | 313.22 ms | 1.98 ms |

The 4,001 ordinary frames averaged 16.76 ms with p95 16.92 ms, main-thread CPU 0.56 ms and scene GPU 1.91 ms. Adding 240 preview flight frames for comparison with the [earlier parcel routes](PARCELS.md) gives 16.76 ms, 16.93 ms, 0.55 ms and 1.89 ms respectively. The cap limits conclusions about GPU headroom.
