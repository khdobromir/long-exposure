# Parcels and terraces

The terrace scene (`--parcels --seed 42`, also available with **N** in the default district) is walkable from the tram avenue to both hills. Approach a short staircase or a ramp through the opening in the wall. Press **B** for the same street network before subdivision, **P** for primary roads and **F10** for untouched terrain. **M** toggles solid-colour previews. They show possible enclosure and sightline loss. They have no interiors or collision. See [buildings](BUILDINGS.md) for the occupied sites.

**L** cycles through regions, parcel boundaries and uses, frontage and access, platform elevation, net earthwork, retaining walls, rejected proposals and off. F9 and L clear each other. In the access view the dark polygon is the candidate footprint. Blue denotes vehicle-compatible approaches, gold pedestrian access and white the entry end. Wall colour encodes exposure. Net earthwork can look neutral where substantial cut and fill balance. See the [controls](../README.md#controls) for mode restrictions.

## Why combine a mask with local polygons?

A lower shopfront can be much narrower than a hillside bend. A stair landing can supply access even when the street graph encloses no block. The generator needs a contiguous parent region, a usable length of frontage and a surface that a person can actually reach.

[Vanegas et al. (2012)](https://www.cs.purdue.edu/cgvlab/papers/aliaga/eg2012.pdf) describe straight-skeleton subdivision and recursive splitting with oriented bounding boxes. Both are useful for closed blocks. Here they would also need rules for open land, offsets around dead ends and holes, and entrance placement. [Emilien et al. (2012)](https://perso.liris.cnrs.fr/egalin/Articles/2012-villages.pdf) explore directional land growth on rough terrain. Our [street generator](STREETS.md#limits-and-influences) already supplies the hierarchy and local directions. Keeping its graph fixed makes comparison possible.

The mask handles topology. Street coordinates preserve orientation and frontage at finer than metre resolution. Convex intersection tests and local clipping suffice for the graded pieces. A pure raster would quantize corners, while isolated frontage strips alone would miss shared regions. No polygon library, interactive editing or persistent mapping across street edits is involved.

## From streets to sites

1. [Integrate streets and stairs](STREETS.md#surface-and-inspection) in a fresh field. [Land extraction](../src/land.cpp) rasterizes the actual profile chords, including turns, dead ends, tram reservation, pedestrian approaches, flights and pads. Each 1 m cell whose centre lies within half the design width counts as circulation. Expand by 1.10 m for the inner shoulder or 2.16 m for stair edges. At junctions of degree above two, reserve a disc of the widest half-width plus 2 m. Overlap counts once. The wider grading blend can continue under a site.
2. Keep a two-cell boundary, mark remaining cells over 68% centre grade unsuitable and protect the lookout radius plus 7 m. From its centre and downhill rim, try targets on the plain in order of increasing absolute X. Protect a 1.3 m band around the first clear sampled line from each origin. A blocked origin supplies no reserved ray.
3. Flood-fill free cells through four neighbours. This handles concavity, separate components and interior exclusions without constructing a polygon around every hole. A region reaching the inside edge of the boundary reserve is open. Retain the region IDs while reserving ground over 32 Manhattan steps from the buffered network. Narrow necks and tiny pockets may exist in the region map without admitting a plot.
4. [Subdivide](../src/parcels.cpp) both sides in tram, stair, collector, residential, local, lane and passage order. Walk cumulative horizontal station, starting 2 m from the end. Use the chord between interval ends as tangent, reverse it for the other side and rotate a quarter turn for the inward axis. Reject midpoint deviation above 1.3 m or chord length below 93% of station length. A single corner touch cannot establish frontage. Stair offers centre on intermediate landings.
5. Seeded widths favour narrow shops below and irregular hillside plots. Some offers intentionally leave a gap. Estimate depth from use, width and crossfall. Try the initial width, 78% and 5.1 m infill, reducing depth in 2 m increments to 7 m for hillside sites or 8 m elsewhere. Rear skew varies with width. A site must fit one region and avoid earlier sites and access strips. Two probes identifying another edge beside the site mark a possible corner. They grant no second entrance.
6. Fit an entrance and pad together. Store the winning dimensions, envelope, footprint and gate. For eligible sites, try attaching a 1.6–3.2 m deep garden to one half of the back. This can form a concave parcel. The garden follows the existing ground and cannot consume another approach. After these allocations, revisit unused landings on stairs with at least five flights. A compact offer moves the frontage 0.15 m closer to the path and fits a 7 m deep hillside site under the same checks.

`Plan` owns the map, sites, rejected positions, wall spans and 8 m spatial bins. A site ID packs the expanded edge index above its proposal ordinal and side bit. Identical inputs, iteration order and build environment reproduce identifiers and geometry. IDs describe a particular generated network. Edits to the graph, compiler changes or different floating-point settings can change them.

## Feasibility and contact

[Terrace fitting](../src/terraces.cpp) insets the pad by 0.36 m in the local coordinates. It samples interior grid vertices and perimeter crossings with grid lines and the NE–SW diagonals. Limit the difference between pad level and underlying street-integrated ground to 0.85 m for commercial sites, 1.85 m for houses and 2.55 m for hillside sites. Try 0%, 35%, 70% and 100% of the difference from the gate to the sample mean, clamped to ±1.15 m. The score balances average absolute change, peak change, rise, run and a small preference for vehicle access. Road earthwork is accounted for separately.

Check five parallel tracks along the approach at intervals up to 0.10 m. Vehicle-compatible gates are 2.6 m wide and require at most 16% approach grade. Pedestrian gates are 1.3 m wide, or 1.1 m at a landing, with up to 42% approach grade. Maximum sampled lateral offset in height is 0.155 m. At the gate use 0.105 m except at landings, where 0.155 m applies. Tram, passage and stair sites allow pedestrian access only. Vehicle compatibility describes the gate and supporting street. It does not simulate turning or parking.

The inner run spans 0.4–2.65 m. Ramp limits are 12.5% for vehicles and 21% on foot. Pedestrian changes over 0.34 m use risers up to 0.18 m at 0.32 m pitch. A half tread at each end centres the risers on the smooth walking profile. The front setback clears the end by at least 0.42 m. Commercial envelopes start at least 1 m behind the frontage, with 0.58 m side margins. Residential minima are 1.55 m and 0.76 m. Leave 0.8 m from the shallower rear end. Require 3.9 m usable depth. The rectangular footprint narrows and shortens the envelope while retaining the front orientation.

[Mesh construction](../src/parcel_mesh.cpp) subtracts each inset pad from the original terrain and road triangles using four half-plane clips, interpolating positions and normals. Outside fragments retain their planes. Pads, entry strips, treads, risers and side returns meet along their edges. Perimeter walls split at triangle changes and where the sign of the retained height reverses. Adjacent plots keep ungraded separation. Preview tops and sides follow the footprint from foundation level and are 3.4 or 6 m high for housing, 6.5 or 9 m for shops and 10 or 14 m for mixed use. Indexed batches stay within 65,536 vertices. The filtered blue channel of the land texture paints approaches beneath the public surfaces. At shops and mixed-use sites without entry steps and with less than 0.36 m of peak earthwork, the approach widens to the frontage with 8 cm of overlap for filtering. If the pad faces directly toward negative Z, lies within 8 m of the district edge at the rear and needs less than 5 cm of earthwork, the apron continues between buildings to that edge with 51 cm of overlap on each side. This changes only the ground mask. The two surveyed quay paths keep their original widths and positions. The gate remains the tested route. Elsewhere the paving follows the fitted gate width. The pad shader measures offsets in gate widths for houses and from one service edge for businesses. These offsets place soil pockets and occasional drain covers. Retaining faces use the owner's stone or block courses, with darker joints and a top band.

`Field::sample` still describes the integrated triangles. `ground` checks the local pad and smooth gate profile before the existing stair contact. The [observer](../src/exploration.cpp) moves a 0.30 m disc in increments of at most 0.14 m against wall segments from either side. Up to four passes resolve a substep. Local discontinuities over 0.16 m block walking. Sliding removes the blocked velocity component. Aerial movement uses clearance above the active surface. Comparisons and regeneration resettle the walking pose, including the saved return position.

## Numerical limits and cost

Cell-centre classification can displace an edge by about 0.707 m. The extra margin includes this half-diagonal. A proposal checks overlapping cells across its whole area. The separating-axis contact tolerance is 0.0001 m. The independent double-precision audit uses 0.00011 m. Degenerate edges of length at most 0.01 m and consecutive edge cross products at most 0.001 m² fail the convexity test. Perimeter tracing skips intervals shorter than 0.00001 m. The projected ground audit allows 0.1 m² error over 160,000 m². This total alone cannot rule out compensating errors.

Cut and fill use area-weighted midpoint samples at up to 0.25 m spacing along and across the actual pad, including ramps and treads. The perimeter samples used for fitting carry no area weight in this calculation. A separate 0.10 m pass on eight districts including 42 and 305 differed by under 0.16% for each district total. This is an empirical comparison, with no bound on individual site errors. Peak change uses the fitted pad against the underlying vertex and perimeter extrema. Reported wall length sums segments whose maximum end exposure exceeds 0.16 m, including gate returns. Height statistics weight those segments equally.

For N cells, extraction and labelling cost O(N) plus the cells visited by expanded chord and reserve bounds. The two view probes have at most 41 × 499 samples each. Each edge has at most 100 proposals per side. The width, depth, gate and elevation loops have finite bounds. Each fit scans local cells, vertices, perimeter and nearby sites. A dense bin can contain all sites, so pair work can be quadratic. Clipping visits the input triangles and nearby candidate pads and processes the resulting fragments. Storage scales with cells, bins, site references, walls and mesh data. A normal step visits only local bins. F3 separately scans streets. No subdivision or GPU upload runs during ordinary walking or M toggles. A synchronous replacement briefly holds two generations.

## Land accounting

The [Release survey](../tests/parcel_metrics.cpp) reports square metres in plan. Sum accepted area including gardens, circulation, buffer, reserve including view bands, unsuitable steep cells, remote open ground and residual free land. Residual equals available cell area less accepted area. Open ground may include isolated level land. Footprints and private unbuilt ground partition accepted area. The envelope contains the footprint. Neither envelope nor footprint should be added to the land total.

Unallocated regions have zero accepted sites. Tiny regions have fewer than 35 cells. A rejected proposal records one reason after the bounded trials, including deliberate gaps. Multiple attempts can concern the same ground. Frontage occupation divides total accepted width by twice the horizontal network length, including walking routes. This differs from both footprint coverage and the street survey's heuristic suitability fraction. Neighborhoods use the frontage origin, with Z below −125 m counted as lower and the rest divided at X = 0 by local west and east. Uses and supporting route classes are independent breakdowns.

## Survey results

Build [parcel-metrics](../README.md#graphics-checks-and-limitations) in Release and pass inclusive bounds. Invalid arguments return 2. A failed district returns 1. The checks include uniqueness, independent projection overlap, mask ownership, frontage, foundation contact, gate traversal in both directions, walls, circulation grades, stairs and finite mesh data. A level entrance in the CSV has a change below 0.01 m. The per-site distributions report minimum, mean, lower median, nearest-rank p95 and maximum for each district.

With the current junction grading, seeds 0–135 and 300–311 produced 40,052 sites, including 2,422 on landings. All 148 districts passed. Repeating 24–55, 67 and 305 reproduced every non-timing column. On seed 42 the 273 sites include 21 on landings. The district has 85 level entrances, 56 ramps and 132 access stairs with 602 steps. The [building survey](BUILDINGS.md#survey) distinguishes occupied sites from view gaps.

Before the junction changes the same seeds produced 40,110 sites, including 2,424 on landings. The repeated 24–55, 42 and 305 rows matched outside timing columns. All 148 districts passed the checks above. Seed 42 retained the original 268 sites and gained four hillside sites. Two flank the long western staircase. The centre and rim counts for terraces were unchanged in this sample. The extra previews blocked one more rim direction on seed 3 and two on 132.

### Baseline before compact landing offers

The following tables, sightlines and timings describe the earlier subdivision. Seeds 0–135 produced 36,416 sites. Adding the separate 300–311 sample gave 39,681. The repeated 24–55, 42 and 305 measurements agree outside timing columns. All 148 districts reached seven destinations in one component. None reported invalid accepted geometry, overlaps beyond tolerance, inaccessible gates, protected encroachments, grade or stair failures. The largest projected discrepancy was below 0.002 m². These results cover a finite sample.

| Per district | Min 0–135 | Mean 0–135 | Max 0–135 | Seed 42 | Mean all 148 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Regions | 50 | 87.71 | 144 | 67 | 87.92 |
| Unallocated regions | 14 | 45.35 | 105 | 22 | 45.64 |
| Accepted sites and pads | 209 | 267.76 | 340 | 268 | 268.11 |
| Rejected proposals | 520 | 637.47 | 736 | 641 | 636.89 |
| Lower / west / east | 86 / 58 / 37 | 99.96 / 89.65 / 78.15 | 115 / 126 / 111 | 100 / 94 / 74 | 100.12 / 90.18 / 77.82 |
| Lane / passage / landing | 7 / 3 / 3 | 20.74 / 20.54 / 13.52 | 45 / 45 / 34 | 20 / 10 / 17 | 20.94 / 20.91 / 13.48 |
| Pedestrian only | 161 | 214.65 | 275 | 222 | 215.18 |
| Vehicle compatible | 36 | 53.12 | 75 | 46 | 52.93 |
| Access stairs | 68 | 112.18 | 160 | 129 | 112.42 |
| Parcel area (m²) | 18,152 | 22,675 | 26,897 | 22,048 | 22,658 |
| Footprints (m²) | 8,897 | 10,913 | 12,761 | 10,561 | 10,899 |
| Cut (m³) | 1,147 | 1,781 | 2,626 | 2,046 | 1,773 |
| Fill (m³) | 1,268 | 1,890 | 2,719 | 1,855 | 1,895 |
| Retaining length (m) | 3,274 | 4,481 | 6,118 | 4,526 | 4,479 |
| Highest exposed edge (m) | 1.77 | 2.28 | 2.55 | 2.15 | 2.29 |

For seed 42 the exclusive budget in m² is 22,047.53 private, 20,800 circulation, 9,818 buffer, 4,887 reserve, 296 steep, 36,334 remote and 65,817.47 residual. Buildings could occupy 10,560.96 m² of the private land, leaving 11,486.57 m². Footprints cover 6.60% of the district, frontage occupation is 21.08%. The respective means on 0–135 were 6.82% and 21.43%.

On 42, 65 sites face the tram avenue, 22 are possible corners and 87 have garden extensions. Of 641 rejected proposals, 303 lacked space, 159 met an earlier claim, 82 lacked access, 17 failed relief limits, 78 left intentional gaps and two met tight bends. The district has 85 level entrances, 54 ramps and 129 stairs with 596 additional steps.

| Seed 42 distribution | Minimum | Mean | Median | p95 | Maximum |
| --- | ---: | ---: | ---: | ---: | ---: |
| Parcel area (m²) | 35.70 | 82.27 | 73.32 | 161.07 | 405.37 |
| Frontage (m) | 5.10 | 7.07 | 6.50 | 11.14 | 21.17 |
| Nominal depth (m) | 7.00 | 11.00 | 9.66 | 16.84 | 21.12 |
| Footprint area (m²) | 13.12 | 39.41 | 29.03 | 84.46 | 265.01 |
| Front setback (m) | 1.18 | 1.93 | 2.05 | 3.02 | 3.30 |
| Absolute gate to pad rise (m) | 0.00 | 0.38 | 0.29 | 1.15 | 1.15 |
| Retaining segment exposure (m) | 0.16 | 0.68 | 0.61 | 1.43 | 2.15 |

Seed 22 has 340 sites including 39 along lanes and 23 at landings. Seed 27 has 209 sites and 342 space rejections. Seed 311 has 200 sites with 26 on the eastern hill and 51,412 m² remote. The dense tram row, gaps around bends and isolated eastern terraces reflect the supporting streets. Small plots and the limited palette of box heights can look repetitive. The boxes are a diagnostic stress case for sightlines.

## Visibility

From 1.65 m above each observation point, test 41 targets at Z = −165 m, X every 10 m from −200 to 200. Compare 499 interior samples per ray against street contact, then terrace contact and finally footprint tops. This approximates occlusion. It can miss narrow features between samples. Targets are at plain height, so blocked ground may still leave a skyline.

The original lookout centre already had zero clear targets on 8, 17, 20, 34, 41, 66, 68, 81, 114, 122 and 127. Terrace construction kept all centre counts on 0–135. At the rim it reduced counts on 10 (41 to 38), 21 (41 to 39), 46 (41 to 40), 79 (39 to 38) and 111 (40 to 38). These shallow lines meet the tops of filled sites. On 122 the rim keeps four and moving from (−82, 116) to (−78, 116) gives 13. With previews those positions have one and four.

On 42 the centre keeps 11 and the rim 41, falling to two and seven with previews. The long western stair still frames the lower district, with 41 targets from above and from an intermediate landing before previews, six and four with them. Looking sideways at a landing can face a blank preview wall. Avoid assuming that every valid footprint should occupy its full possible height.

## Cost on the reference laptop

Release on a Ryzen 5 7430U with integrated Radeon graphics and Mesa 26.3.3, native Wayland, fullscreen 1920 × 1080 at 60 Hz, vsync requested and a 60 FPS cap. A local instrumented run drove the same observer and scene with the statistics overlay. All 4,236 exploration frames were visible and focused. The eight routes included a tram frontage, a local residential street, a retaining wall, a short stair, the full western stair in each direction and aerial views with and without previews. No parcel generation ran on these routes.

| Measurement (ms) | Earlier street district | Parcel district |
| --- | ---: | ---: |
| Mean interval during exploration | 16.76 | 16.79 |
| Mean scene GPU time | 1.60 | 1.79 |
| Mean CPU generation on seeds 0–135 | 216.11 | 283.72 |
| Mean hidden rebuild, 48 calls | 208.52 | 272.68 |
| Mean visible regeneration interval, four changes | 202.69 | 266.77 |

These are separate runs with different route mixes. Frame intervals include pacing. Median, p95 and maximum for ordinary movement were 16.75, 17.05 and 17.53 ms. Main thread CPU averaged 0.64 ms, swap 0.60 ms and limiter sleep 15.65 ms. GPU timer queries cover scene drawing only. The first two street comparisons averaged 217.77 ms, primary comparisons 196.07 ms and the four original terrain switches about 16.82 ms. Synchronous replacements can pause movement noticeably.

On 0–135 the CPU averages in ms were 200.63 through street integration, 13.24 for land extraction, 1.28 for subdivision, 3.73 for eligibility, 15.03 for fitting and volumes, 7.84 for access, 2.06 for wall and surface records, 13.02 for the street meshes and 26.89 for clipping, parcel meshes and a field copy for comparison. The survey excludes independent checks and GPU upload. On the combined 148 seeds generation averaged 285.67 ms. Seed 305 took 506.10 ms, including 423.79 ms through streets. Six isolated rebuilds on this seed averaged 486.98 ms with 334.58 ms in primary generation. The 500 ms target describes typical generation. Expensive route searches can exceed it.

The plan averaged 3.56 MB and the measured temporary array payload 23.08 MB including 14.72 MB of mesh data on 0–135. These estimates omit allocator and driver overhead. Seed 42 has 383,939 vertices including previews, 350,128 base triangles and 2,680 optional triangles. Across the 48 hidden replacements upload submission averaged 2.30 ms and a subsequent GPU drain 0.57 ms. A separate failure exercise interrupted generation, mesh and texture uploads and mode changes. The previous scene remained usable. Upload and release counts balanced before context shutdown.

## Limits of the model

The frontage order favours earlier streets and the local trials can miss usable shapes. A site with a feasible foundation still needs architectural design. The approach test models a walking path and a gate, with no simulation of vehicle manoeuvres, interior access, structural loads or drainage. The metre mask can soften a path marking, and the smooth stair contact differs slightly from the visible treads. Short retaining spans and long rows of similar plots can make an otherwise irregular slope look repetitive. The visibility test samples the height field and footprint tops. Use ground-level views to judge walls, openings and the space between neighbouring sites.
