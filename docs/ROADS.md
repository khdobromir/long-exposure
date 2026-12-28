# Primary roads

The northern tram avenue, central valley and two climbs give the district a readable structure from eye height. The west road winds up to the overlook. The east road has room for a wider traverse. A common landform keeps the district recognizable across seeds. Terrain and available space determine the bends and which return connections fit. Use `--roads` to explore this network independently. The [street scene](STREETS.md) adds local streets and walking connections to a copy of the primary graph. The [default district](BUILDINGS.md) fits sites and buildings after street integration. Press P there to compare the two networks. The statistics below describe primary roads alone.

## Coordinates and configuration

One world unit is a metre. In district coordinates X increases east, Z south, Y up. A horizontal `Vector2` stores X and Z in its x and y fields. Grades are signed rise per horizontal metre along a direction. The planner and validation thresholds use absolute grade. Multiply by 100 for percent. The angle in degrees is atan of the ratio converted to degrees.

[Designs and search settings](../src/routing.hpp) and [network settings](../src/roads.hpp) are CPU values. Width includes the edge treatment. Bend coefficients have units of m².

| Class | Width | Preferred grade | Hard limit | Minimum radius | Bend |
| --- | ---: | ---: | ---: | ---: | ---: |
| Tram | 16 m | 3% | 5.5% | 30 m | 240 |
| Collector | 7 m | 8% | 14% | 10 m | 90 |
| Residential | 4.5 m | 12% | 19% | 5 m | 38 |

These are game design choices. The reference site uses the [coastal landscape](TERRAIN.md), its ordered west ridge, east spur, valley and first terrace. Revisit site scoring, material dimensions and clearance when changing scale or landform. The shader assumes the current 16 m tram width.

## Graph and construction order

[Network generation](../src/roads.cpp) keeps seven named targets and their resolved node IDs separate from the sampled graph. A node stores a position, profile elevation and incident edge IDs. An edge stores its two node IDs, class, design, ordered points, horizontal length, peak profile grade and minimum sampled radius. IDs index vectors within one generation. Incidence is undirected. Sample order supplies the direction for signed grade and station. Raw paths and failure causes belong to connection attempts. There is no dependency on mesh or GPU identity.

1. Cross the plain halfway between its northern boundary and the foot of the hills. Only the tram portals may reach the east and west limits.
2. Select the lower junction target by looking uphill across the middle 22% of the width. Minimize elevation plus eight times local grade plus 0.04 times distance in X to the valley centre. Connect to a valley site near half the channel peak Z.
3. Search downhill from beside the overlook. Try collector forks near the foot of the climb, then 28 m south and 24 m north of it. Reserve a disc of radius 0.3 times the valley half-width at the valley node during this search. Without the reserve a descent can cut off access to the eastern slope. Before committing the refined ascent, require an eligible interior sample within 0.4 ridge half-widths (58 m) of West ridge. If it misses, try the next candidate pair. Rank only samples inside this radius when placing the junction.
4. Release the reserve and climb from the valley node to the eastern spur.
5. Attempt a collector return to the east end of the avenue and a residential return to the west. Each gets up to three candidate attachments. Earlier routes keep their space.

Destination regions use a 4 m lattice with radii of 20 m (valley), 16 m (overlook) and 24 m (east). Rank by `0.52 × target distance + 42 × local grade + 2 × absolute height error`. Desired heights add 27%, 98% and 83% of the plain-to-terrace relief respectively. Exclude protected sites and a 12 m boundary strip. Stable sorting retains up to four options spaced at least 8 m apart. Interior junctions minimize distance to target plus 80 times profile grade, staying at least 20 m from either end. Only accepted paths materialize attachments. A split shares the exact sample, redirects incidence, preserves the head ID and measures both halves again.

The unsigned seed drives the original field. Routing consumes no random stream. Fixed iteration order, stable site ranking and search ties by state ID give repeatable results within one build environment. Floating-point ties can vary across toolchains.

## Directed search

[A*](../src/routing.cpp) uses a start-relative lattice at 4 m spacing. Each state combines cell and incoming step. There are 32 directed primitive offsets with components from −3 to 3 and greatest common divisor 1. This gives horizontal runs from 4 to about 14.42 m. The start has no incoming bend. Off-lattice goals get explicit final chords up to 3.61 spacings away, normally at least half a spacing. Search retains the cheapest arrival until the frontier cannot improve it. On-lattice goals are accepted on removal from the queue. Directed traversal costs are cached per destination state. Stale queue entries are skipped.

### Cost in metres

Divide a chord of length L into `ceil(L / 1.5)` equal intervals of length h. For each interval compute g from the absolute height change divided by h. Let p and m be the class preferred and maximum grades.

```text
G(g) = 1 + 0.42 (g/p)² + 5 (max(0,g-p)/(m-p))²
C    = max(abs(left-centre), abs(right-centre)) / halfWidth
B    = max(0, 1 - edgeClearance / 12)
step = h × (sum G(g) + trapezoidSum(2 C² + 0.5 B²))
turn = bend × 2 (1 - cos θ) / ((previousLength + L) / 2)
```

Each cross-section uses both edges normal to the chord. The edge height differences used in C are measured against the original centre height. The trapezoid sum halves the two endpoint weights. Edge clearance subtracts half the road width from distance to the nearest map boundary. B is zero for the tram route. The total is the sum of step and turn costs.

Reject excessive grade, C above 0.65, edge height differences above 2.1 m and turns requiring more than half of either adjacent step for `minimumRadius × tan(abs(θ)/2)`. Check corridor bounds and closest approach to protected discs. Each terrace reserves its radius plus the 5 m shoulder and 1 m margin before adding half-width. A metre raster marks existing road samples expanded by both half-widths and a 2 m setback. A connection has an apron of 1.5 times that combined distance and requires at least 55° separation from the existing outgoing arms. Final geometry has a separate clearance check.

For remaining horizontal distance D and absolute rise H, set

```text
b = 5 / (m-p)²
q = sqrt((1 + b p²) / (0.42 / p² + b))
s = max(D, H/q)
heuristic = s G(H/s)       (zero at the goal)
```

Convexity of G and the triangle inequality bound the grade cost below by the cost of spreading H evenly over any remaining length at least D. Minimizing that expression gives q on the upper branch since the base grade coefficient is below one. Ignoring the other nonnegative costs and obstacles preserves a lower bound. Small synthetic searches compare against zero-heuristic Dijkstra. This reasoning covers the discrete cost model. Incremental site selection, the expansion cap and subsequent refinement preclude a global network optimum.

Invalid settings or endpoints, blocked departure or arrival, exhaustion, the 76,000-expansion budget per search and failed refinement are distinct outcomes. Try the next candidate pair in order. Never insert an unchecked chord. Failed optional links leave the primary network usable. Required misses appear in the console, F3 count and survey exit status.

## Centreline and heights

[Refinement](../src/road_geometry.cpp) merges collinear steps and inserts circular fillets. For a turn of angle θ use the smaller of four times the design radius and half the shorter adjacent length divided by tan(abs(θ)/2). This leaves room for the neighboring fillet.

Try symmetric triangular smoothing with nominal half-windows of 9, 5 and 2 m on a half-spacing polyline. Shorten the filter near endpoints. Resample to at most 0.8 m. The last fallback samples the arcs at one eighth of the final spacing and resamples directly, without filtering. On seed 61 two 5.066 m fillets previously produced radii below 5 m after chord approximation and a second resampling. The fallback keeps the same search and strict three-point test. It spends extra arc samples only after the smoother candidates fail.

Sample the original elevation along the line. Pin both endpoints, filter over a nominal 10 m half-window, constrain reachability from the start, project backwards and filter again at half the window. A final forward pass enforces reachability of the end. Use 98% of the class limit for this profile. Ease junction landings over 7 m and try a 91% cap where feasible. Retain the previous profile if the adjusted one fails validation.

Validate every candidate for finite coordinates, width, boundary and terrace clearance, grade, cut/fill and cross-slope. The centre may deviate at most 0.85 m from original ground. For consecutive horizontal chords u and v, the circumradius is `|u| |v| |u+v| / (2 |u × v|)`, infinite on straight runs. Reject radii below the class minimum. Sampled footprint checks leave 1 m between corridors beyond connection aprons and on returning bends separated by more than two widths along the road. The survey also intersects nonadjacent chords, allowing shared graph endpoints.

## Construction and contact

[Integration](../src/road_surface.cpp) starts from the original field on every rebuild. Rasterize the bounds of each chord expanded by half-width plus the 5 m shoulder. At each vertex use the nearest projection per continuous visit by an edge. A returning bend that leaves and re-enters range contributes twice, so both sides shape the intervening bank. This avoids abrupt changes where the nearest side switches.

For distance d and reach R, use `a = smoothstep(0, 1, (R-d)/5)` and `weight = a/(1+d²)²`. Blend the original toward the weighted average of projected heights by the largest a. Clamp cut and fill to 2.1 m. Keep the northern plain fixed. The same operation combines T-junctions and multi-arm intersections.

A bend's inner edge can be steeper than its centre. Split centreline chords at the grid lines and cell diagonals. For each crossed triangle, project its three heights onto the permitted directional-grade interval using 99% of the class cap. Clamp corrections to the earthwork limits relative to the original field. Stop below 0.00005 m maximum excess or after 40 passes, then check against the actual hard limit. An invalid surface aborts scene replacement.

Build the terrain mesh once from this field. Transfer whole changed or road-adjacent triangles to a road batch per 200 × 200 cell section. Each triangle occurs exactly once. Positions, winding, normals and the NE–SW split agree with walking and flying queries across seams. The primary network submits 320,000 triangles in eight batches. F10 switches to four original sections, loaded on demand.

The [terrain shader](../assets/shaders/terrain.frag) combines interpolated class insets, joins streets with a smooth maximum, and draws muted asphalt, verges, edge stripes, interrupted collector dashes and two pairs of rails flush with the surface. The track centres are 1.62 m either side of the axis with rails 0.72 m either side of each track centre. Material bands share the mesh with the ground. F9 grade uses the profile with breaks at 5%, 8% and 12%. Cut/fill uses blue and orange saturating at 1 m. F2 and F4 remain available. See [controls](../README.md#controls).

## Validation

Build and run [road-metrics](../tests/road_metrics.cpp) as shown in the [README](../README.md#graphics-checks-and-limitations). Its optional pair of unsigned seed arguments is inclusive and defaults to 24 and 55. Exit 2 indicates invalid arguments. Exit 1 means at least one district has missing anchors, multiple components, invalid final geometry or unintended crossings. A rejected search, a discarded smoothing window, a candidate that exhausts all windows and a missing optional link are different events. The CSV counts the first three as `routing_failures`, `refinement_rejections` and `geometry_failures`. Standard error names unbuilt links and required misses.

`plan_m` and the overlay length are horizontal. Class lengths and `length_m` use the 3D profile. Unprefixed grades use that profile. For `surface_*`, the survey independently splits each chord at every cell and diagonal crossing in double precision and samples the constant gradient inside each triangle. Both distributions use physical lengths on their respective lines. The p95 is the first grade reaching 95% of cumulative length. `profile_error_m` is the maximum vertical difference at centreline samples. Earthwork statistics include all grid vertices, including unchanged ones.

On seed 305 the first valid ascent came no closer than 68.61 m at eligible samples. The alternate passes within 23.26 m, with the selected junction at 23.29 m. All seven destinations connect under the original budgets and grade and earthwork limits. East return exhausts the search and remains optional. A repeat on seeds 0–135 reached all 952 destinations in connected graphs.

The seven tests in the primary road measurement run passed in GCC Debug, GCC Release, Clang Debug and GCC Debug with ASan and UBSan. The OpenGL test ran under XWayland. The three instrumented road rebuilds made the original 20 s deadline unreliable. Sanitized builds allow 60 s for this test. The normal deadline remains 20 s.

### GCC Release results

| Inclusive seeds | Connected | Reached | Two loops / one | Mean profile length | CPU mean / max |
| --- | ---: | ---: | ---: | ---: | ---: |
| 24–55 | 32/32 | 224/224 | 23 / 9 | 1,591.07 m | 152.41 / 280.97 ms |
| 0–127 | 128/128 | 896/896 | 99 / 29 | 1,612.73 m | 151.76 / 280.49 ms |
| 128–135 | 8/8 | 56/56 | 7 / 1 | 1,629.59 m | 149.16 / 160.77 ms |

Each range was timed independently. All had zero invalid final geometry and zero unintended crossings. The 32 overlapping records agree on every non-timing column. The extended survey logged 861 searches, 115 search failures, 50 rejected windows and seven candidates with no valid refinement. Of the 29 missing return links, 27 had no feasible departure and two exhausted refinement (100 west and 125 east).

On 0–127, network length varied from 1,373.83 to 1,773.25 m. Mean absolute profile and surface grades both round to 6.33%. The mean of per-seed surface p95 values was 13.52%. Peak surface grades by class were 0%, 13.861% and 18.8123%. The smallest measured radius within an edge was 5.046 m. Maximum profile-to-surface deviation was 3.85 cm or less at samples. Peak cut and fill were 1.611 m and 1.598 m. A mean 10.50% of vertices changed, with a district-wide mean absolute change of 2.49 cm.

Seed 42 has 12 nodes, 13 edges and two loops. Its 1,650.25 m profile includes 400 m of tram, 433.87 m of collector and 816.38 m of residential streets. The profile peaks at 17.29% and the surface at 18.81%. Seed 61 now reaches the east spur on the fourth refinement window and has a minimum radius of 5.063 m. Seeds 60 and 88 also reach all seven anchors.

The survey probes 41 lines of sight to the plain at Z = −165 m from 1.65 m above the terrace centre and north rim. Seeds 34 and 41 retain zero visible targets at the centre, with 13 and 9 respectively at the rim. Only seed 91 changed a count in 0–127, from 39 to 36 at the rim. Protecting terrace heights cannot guarantee the entire view across distant earthworks.

## Cost and resources

The 101 × 101 lattice has 326,432 directed slots at 12 bytes each. For H headings, N cells and F queued entries, state and queue space is O(NH + F) plus the clearance mask and turn table. Precomputing turns costs O(H²). Each expansion tries H successors with logarithmic heap operations and bounded chord sampling at fixed settings. The dense table is local to one search. It caches primitive costs across incoming headings. The extended sweep averaged 57,776 expansions per district and 108.51 ms in search. Peak frontier was 17,717 entries. Candidate self-clearance and the offline intersection check can be quadratic in centreline sample count.

Mesh construction is linear in terrain size. Projection visits only expanded chord bounds. Grade projection uses at most 40 passes over the crossed triangles. Ground queries remain constant time. The optional nearest-road diagnostic scans the lines. No path search, mesh upload or terrain editing occurs during normal exploration.

Seed 42 storage estimates from vector capacities and element sizes on 64-bit Linux are 2,760 bytes for network metadata and adjacency, 24,852 for profiles and 2,816 for raw paths. The peak reported routing allocation over 0–127 is 4,475,297 bytes for states, heap capacity, mask and turn table. Road batches carry about 1.94 MB of vertex attributes and indices on seed 42. The extra original field costs 643,204 bytes. Integration temporarily uses about 13.5 MB for projections, blends, pavement and heights on the reference grid, plus touched indices and constraints. Replacement holds old and new resources together. Driver and allocator overhead are outside these payload estimates.

### Timing boundaries and hardware

The CPU survey times from field generation through mesh extraction, excluding validation statistics and GPU uploads. The planning timers are exclusive. Network time is the remainder after site selection, search, refinement with validation and profile building including junction easing.

On a Ryzen 5 7430U with integrated Radeon graphics and Mesa 26.3.3, a separate hidden XWayland run measured 48 synchronous Release rebuilds. Seeds 24–55 were followed by four cycles of 60, 61, 88 and 42. Mean host costs in milliseconds were as follows.

| Field | Sites | A\* | Graph | Refinement | Profile | Integration | Terrain mesh | Road mesh | Upload |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 13.58 | 0.09 | 110.61 | 0.08 | 4.02 | 1.08 | 13.53 | 5.11 | 5.36 | 0.82 |

The call through return, including old resource disposal, averaged 154.47 ms with p95 182.03 ms and maximum 282.62 ms. The post-return GPU synchronization wait averaged 0.08 ms. Upload is host submission time. F3 total ends before temporary destruction and includes any extra original scene rebuild during comparison. The upload field covers the integrated batches in that case. Process peak RSS was about 107.6 MiB. The instrumented run balanced 413 mesh uploads and releases including three simulated partial upload failures.

A visible focused 1920 × 1080 Wayland run used the Release application objects, scripted input and real frame time. Across 600 frames walking, detaching and climbing with VSync requested and the normal cap, the mean interval was 16.78 ms (59.6 FPS), p95 17.06 ms and maximum 17.44 ms. Mean main-thread CPU time was 0.48 ms. Swap and sleep wall times averaged 0.41 and 16.01 ms. A separate OpenGL elapsed-time query around the scene draw averaged 1.27 ms, excluding the diagnostic overlay and presentation. These clocks overlap. The compositor controls presentation and the limiter obscures spare capacity.

## Limits

This is a finite, single-height district with fixed construction priorities and bounded site choices. Unseen seeds can fail. Longitudinal limits apply along the centreline. Off-axis banks can be steep and the metre grid can facet paint and shoulders on tight bends. Junctions are at grade and collector dashes stop near intersections. Screen-space graph markers can overlap in distant ground views. Regeneration is synchronous and visibly pauses exploration. The 120 m flight ceiling remains in place. The full-district captures use an external validation camera.

## Research influences

- [Galin et al., Procedural Generation of Roads (2010)](https://perso.liris.cnrs.fr/egalin/Articles/2010-roads.pdf) motivates directional terrain cost, extended neighborhoods and excavation. This implementation uses heading states, short circular fillets and a height-field surface. Clothoids, bridges and tunnels are outside scope.
- [Chen et al., Interactive Procedural Street Modeling (2008)](https://www2.cs.uh.edu/~chengu/Publications/streetModeling/street_modeling.html) informs the distinction between geographical guidance and an editable graph. Local streets use a doubled-angle field without an interactive editor.
- [Hnaidi et al., Feature based terrain generation using diffusion equation (2010)](https://perso.liris.cnrs.fr/egalin/Articles/2010-terrain.pdf) informs the authored geographical features and local control of heights. The district evaluates curves directly and blends corridors locally without a diffusion solver.
