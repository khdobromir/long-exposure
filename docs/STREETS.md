# Local streets and hillside walks

Start with `--streets --seed 42` or press B from the default [built district](BUILDINGS.md). From the western lookout, the long road follows the ridge while a concrete stair drops straight toward the valley. The lower plain has shorter cross streets and the eastern ridge has a separate cluster of contour roads. The generator leaves much of the steep ground open.

Press **P** to compare [primary roads](ROADS.md) with the full district. **F10** switches to the [original field](TERRAIN.md). Both change the active walking surface. **F9** cycles through the road inspections, then the orientation field, potential development depth, pedestrian links, landings and distance savings. Raw search and refined route overlays describe the primary planner. The graph shows the active network. See [controls](../README.md#controls).

## Street hierarchy

Widths, profile grades and radii are game parameters in [streets.hpp](../src/streets.hpp). All grades are rise divided by horizontal run. The preferred values describe the designs. Local growth uses explicit feasibility tests and a constrained profile instead of the primary search cost.

| Class | Width | Preferred | Hard limit | Minimum radius | Access |
| --- | ---: | ---: | ---: | ---: | --- |
| Local residential street | 3.8 m | 10% | 18% | 6 m | Vehicles and walking |
| Residential lane | 2.7 m | 13% | 21% | 3 m | Vehicles and walking |
| Passage | 1.9 m | 15% | 25% | — | Walking |
| Stair connection with approaches | 2.1 m | 40% | 76% | — | Walking |

The three primary classes keep their designs. Access describes graph searches. There are no simulated vehicles or walking restrictions on open ground.

## Orientation and development space

[Street growth](../src/streets.cpp) evaluates guidance on demand and records a 40 × 40 survey at 10 m intervals. At point p, use the nearest sampled primary tangent c within 65 m and its distance d. Farther away, use the east axis and d = 65. At a departure, use the supporting road and d = 0. S is smoothstep after clamping its argument to [0,1].

```text
g = (h(x+6,z) − h(x−6,z), h(x,z+6) − h(x,z−6)) / 12
q = length(g)
t = (−g.z,g.x) / q                        if q > 0.00001, else (1,0)
D(v) = (v.x² − v.z², 2 v.x v.z)
plain = lerp((1,0), D(normalize(c)), 0.42 S(1 − d/65))
hill = S((q − 0.035) / 0.15)
a = lerp(plain, D(t), hill)
angle = atan2(a.z,a.x) / 2
```

D gives the same double angle for opposite unit vectors. Use D(t) if the squared length of a falls below 0.0001. Choose the sign of the recovered axis to agree with travel. On flatter terrain a transverse turn is also possible. Fully developed contour guidance takes over at an 18.5% gradient. These 12 m differences guide direction only. Contact uses the actual terrain triangles and stair profiles.

Let b be distance to the district boundary and r distance outside the terrace radius. The suitability score is

```text
S((b−4)/16) × S((r−5)/18) × (1 − 0.58 S((h−10)/40))
× (1 − S((q−0.16)/0.38)) × (0.55 + 0.45 S(1−d/120)).
```

This favors accessible low ground and leaves space around the lookout. After growth, each survey point measures the distance to the nearest sampled corridor minus its half-width, capped at 30 m. Green points have 8 to under 30 m of depth and suitability above 0.35. Amber indicates the same depth on more difficult ground. Gray indicates shallow or distant open land. The reported fraction uses all 1,600 points as its denominator. It estimates available space without proving continuous frontage, access or plot feasibility.

## Growth and junctions

1. Index centreline samples in 12 m bins. From the terrace centre and downhill rim, reserve visible directions toward 41 points on the plain at Z = −165 m. Sample the original field at 499 interior positions per ray from eye height. Reject a proposed point within half-width plus 3 m of a reserved ray if its profile comes within 0.12 m of the ray height or rises above it. This approximates the effect of filled shoulders.
2. Grow from primary streets, then from the new branches. Start at 15–28 m along each edge and advance by 20–32 m plus up to 13 m on hills. Consider both sides except the outer side of the tram avenue. Keep the candidate if a seeded value u is at most `0.38 + 0.60 suitability`. Lower scores `u + 0.33 (1 − suitability)` go first. The second generation and first-generation scores above 0.68 produce lanes.
3. Steer from the road normal toward the field. Trace 5 m chords with a 46% heading correction capped at 0.36 radians per chord. Nominal budgets are 42–84 m and 28–60 m respectively, with one extra tracing step possible. Stop near a boundary or obstruction, on a reversal, below 0.065 suitability or above the design grade limit plus 0.07 in the proposed direction. This last test prunes traces before final fitting.
4. From 15 m onward seek a compatible attachment within 11 m and more than 18 m from the start. Interior departures normally require 14 m from an end and targets require 13 m. An opposite arm with score below 0.44 may reuse a three-arm node. Test outgoing directions against each existing arm, with a final maximum cosine of 0.77. A free end needs at least five chords. Second-generation candidates above 0.29 must connect back. Stop after two generations or 85 accepted routes.
5. Apply [fillets and profile fitting](ROADS.md#centreline-and-heights) with 0.8 m sample spacing, 4 m horizontal smoothing and a 5 m profile window. Reject violations of grade, radius, boundaries, terrace clearance, self-clearance, centre cut of 0.85 m or edge cut of 2.1 m. Cross-slope limits are 0.46 for locals and 0.54 for lanes. Outside junction aprons require 7 m between sampled corridor edges. At every fourth sample probe both sides 10 m from the axis. At least three probes must have grade below 42% and more than 4 m clearance from existing streets.
6. Split only accepted connections. The [graph](../src/roads.cpp) holds undirected incidence, endpoint IDs and ordered 3D profiles. A split shares the exact sample, keeps the head ID, transfers the old endpoint to a tail and remeasures both halves. Split the later sample first on a shared edge. Rebuild the spatial index and resolve pending sites by position after mutations. The primary graph and anchor IDs remain available separately.

Each accepted street counts once, regardless of subdivision. F3 reports horizontal length and the independent cycle count `edges − nodes + components` including pedestrian links. The survey reports physical lengths and local vehicle loops separately.

## Choosing walking routes

Sample dead ends and interior sites at least 7 m from junctions, generally at 5 m intervals after a seeded first offset. Consider pairs 13–70 m apart with departure cosines at most 0.78 and absolute rise H at most 0.57 times plan distance L. The footway setback from unrelated vehicle edges is 2.8 m and from other footways 13 m, outside the intended mouths.

An edge costs the sum of `hypot(horizontal chord, height change)`. Dijkstra starts at the two ends of the source edge with their respective profile distances from the site. Add the destination offsets and also test direct travel on a shared edge. Exclude disconnected pairs. For existing walking distance B and direct estimate C = hypot(L,H), require B ≥ 2.1 C and B − C ≥ 60 m. Rank descending by

```text
min(350, B−C) + 9 min(8, B/C) + 12 min(H,12) + 360 H/L + 3 V + u
```

V is the positive part of the signed drop toward local north, weighted by the northward component of the unit direction and capped at 12. The small seeded term u breaks close ties. Recompute the route against previously accepted links and check both thresholds against the fitted 3D length. The savings overlay records the gain at insertion. Gains overlap and cannot be summed into a single journey. Try at most 2,400 ranked offers and accept at most 24 links, including up to 12 stairways.

## Steps and contact

For a rise over 2 m and average grade above 16%, try straight stairs first. Leave 4.9 m plus the oblique half-width of the receiving road at each end. Try extra insets of 0, 1.5, 3 and 5 m. Reserve 3 m of level approach at either end and constrain the sloping approaches to 24% in the design. Fallback passages require an overall grade of at most 19% before profile fitting.

[Stair fitting](../src/stairs.cpp) enumerates 6–180 integer steps. For deck rise Y and run X, evaluate

```text
flights = ceil(n / 15)
riser = Y / n
tread = (X − 1.35 (flights − 1)) / n
error = abs(riser − 0.16) + 0.25 abs(tread − 0.33)
```

Minimize error among risers 0.13–0.19 m and treads 0.25–0.40 m. Flight f starts at step floor(n f / flights). Interpolate each level directly between the endpoints. The final level is the requested high endpoint. Intermediate landings are 1.35 m long, end pads 1.5 m. One indexed mesh contains risers, level treads, landings, end walls and side skirts.

The [foundation](../src/stairs.hpp) reserves the underlying grid within 1.42 m of the deck and pads. Lower the bed 25 mm and taper an additional depression around each flight start to prevent a triangle cutting through the transition. Reject excessive earthwork, overlap with the plain, inadequate centreline clearance and profiles over 1.55 m from original ground. All grid edits retain the 2.1 m cut/fill bound.

`Field::ground` looks up one stair ID by cell. Walking follows a linear slope within each flight and holds the exact landing height. A tread stands at most one riser above that profile. Beyond a side or end, blend back to the terrain over 0.65 m. The 1.65 m eye height, speed controls, aerial clearance and saved viewpoint use the same contact query. The survey checks deck and edge contact to 0.1 mm and samples clearance at 8 cm intervals. The profile length represents continuous walking, excluding vertical travel over individual riser faces.

## Surface and inspection

Where a local street or walking connection splits a through street, the two arms of the higher class share the nearest projected profile. This prevents a steep side path and the radial end of the opposite arm from pulling a wheel track uphill. The correction fades along the arms over the last 3 m of their grading reach and across the road from 1.5 m inside the corridor to 4.5 m outside. At stairs it also fades toward the first level chord at each end. Equal peers retain the weighted junction surface. The hard grade and excavation checks still apply.

Keeping the through road level across its width shortens the distance available to climb to a stair. Where there is room, spread the rise between half a metre beyond the road half-width and one metre before the first level chord. Interpolate along parallel lines on a fixed copy of the blended ground, fading the adjustment at the verge and over 1.5 m of each bank. This leaves the pad and stair dimensions intact. The 24% approach design starts on the road axis. The finished path can be steeper near the junction.

Integrate the expanded graph into a fresh copy of the base heights. Project grade constraints on every crossed triangle along the route, using double precision to find short crossings near grid vertices. Targets are 99% of each primary cap and 96% of the added classes' caps. Allow up to 320 passes on an expanded graph and 40 on primary roads alone. A failed hard grade check aborts replacement.

On seed 67, sample the walking surface every 0.5 m along both paved edges of the collector. At nodes 105 and 78 the largest change between consecutive grades fell from 16.9 to 5.5 and from 21.8 to 4.6 percentage points respectively. On the adjoining stair paths at 105 and 113, the largest absolute grades across five tracks fell from 50.2% and 37.8% with through-road protection alone to 37.3% and 35.7% after spreading the climb. These are local measurements. The hard route checks follow the centreline.

The [terrain shader](../assets/shaders/terrain.frag) combines the original road bands with three byte-encoded insets and a signed lateral offset in units of path half-width. Interpolate the offset before taking its absolute value, cap the ends radially and stop concrete at the public verge. Only vehicle branches interrupt the gutter and white stripe. Their asphalt meets the actual paved edge. Private approaches shade the ground before the street pass. Muted asphalt, lighter lanes and pale concrete distinguish routes without adding centre lines. Stair decks share one draw batch. F9 grades mark the stepped section as steep, including its landings. Cut/fill hides the deck to expose the foundation. The F3 ground height follows walking contact while its slope comes from the triangle underneath.

A pedestrian shortcut has a covered gutter on one side and lightly spaced transverse joints. Its normalized offset sets the lateral position of the grate. Negative station values in the existing paint coordinate carry distance along the shortcut. A collector owns that coordinate up to 1.5 m beyond the paved edge. The grate fades at the transition. Both quay paths use the same treatment in world coordinates. These marks add no steps or collision shapes.

## Determinism and cost

Coordinate hashes at one-eighth-metre precision and separate seed offsets drive starts, side selection, lengths, pedestrian sites and tie breaks. Stable sorting and fixed fit order avoid global random state. Repeatability is scoped to one build environment.

For S profile samples and K accepted links, reindexing costs O(K S) plus clearing bins. Local queries visit nearby bins, with O(S) worst case. For P sites the pair filter is O(P²) and sorting M offers takes O(M log M). Dijkstra costs O((V + E) log V) on this sparse graph, once per eligible source and again for surviving offers. Endpoint offsets scan the relevant profile. The offline crossing check is quadratic in S. Ordinary movement performs a single cell lookup and a bounded flight scan. The optional nearest-road diagnostic scans the lines. All planning and uploads are synchronous.

## Validation

Build the opt-in [street survey](../tests/street_metrics.cpp) with the [README instructions](../README.md#graphics-checks-and-limitations). Two optional unsigned seed arguments give inclusive bounds. A single case uses the same number twice, for example `./build/release/street-metrics 102 102`. Exit 2 indicates bad arguments. Exit 1 indicates a failed connectivity, geometry, access or surface check. Use `--streets --seed 102`, P and F10 to compare that site. The display-free survey independently crosses the final terrain triangles and samples the continuous stair connection in 16 intervals per profile chord. It replays shortcut additions on the subdivided vehicle graph and checks each prior distance within 1 cm.

The street-only figures below predate the parcel layer and the junction changes. The current surface passed the road and street checks on seeds 0–135 and 300–311. Repeated runs on 24–55, 67 and 305 matched in every non-timing column. The 21.10% suitability estimate below describes the point survey only. For measured parcel and footprint coverage see [land accounting](PARCELS.md#land-accounting).

All eight tests in the street-only run passed under GCC Debug, GCC Release, Clang Debug and GCC Debug with AddressSanitizer, leak detection and UndefinedBehaviorSanitizer. Graphics checks used XWayland. The following GCC Release surveys timed generation through CPU mesh extraction, excluding the additional checks and GPU submission.

| Inclusive seeds | Mean local routes | Mean links | Mean stairs | Mean total length | CPU mean / max |
| --- | ---: | ---: | ---: | ---: | ---: |
| 24–55 | 43.72 | 21.09 | 10.19 | 4,466 m | 217.08 / 347.84 ms |
| 0–127 | 43.76 | 21.26 | 10.05 | 4,525 m | 216.26 / 340.32 ms |
| 128–135 | 44.00 | 21.00 | 9.88 | 4,556 m | 213.59 / 233.25 ms |

Count the overlapping 32 seeds once. All 136 districts connected all seven anchors in one component. The checks found zero unintended crossings, invalid final geometry or failed stair fits in the accepted network. The generator discarded 6,743 street attempts and 147,655 ranked pedestrian offers, including obsolete sites and detours shortened by earlier links. Thirty primary networks lacked a second optional return. The repeat survey matched every non-timing column.

Each seed added 34–56 vehicle routes, 12–27 local loops, 14–24 walking links and 5–12 stairways. Local routes reached above 25 m on both hills in all 136 cases. The mean gap from a local or lane edge midpoint to a nonincident vehicle corridor, subtracting both half-widths, was 17.28 m averaged across seeds. The smallest measured gap was 2.03 m. Junction aprons and splits can leave small pockets. The suitability fraction ranged from 16.69% to 24.44%, averaging 21.10%. A mean 26.01% of height samples changed by more than 0.01 mm. Maximum cut and fill were 2.091 and 2.075 m.

| Class | Highest profile grade | Highest integrated grade |
| --- | ---: | ---: |
| Tram | 0% | 0% |
| Collector | 12.740% | 13.865% |
| Residential | 17.290% | 18.909% |
| Local | 17.640% | 17.328% |
| Lane | 20.580% | 20.231% |
| Passage | 24.501% | 24.475% |
| Stair connection | 75.338% | 75.349% |

Seed 102 had the highest integrated residential grade, below its 19% limit. Seed 6 exercises very short triangle crossings. Seeds 34 and 41 have no clear rays from the original terrace centre and retain 13 and 9 at the rim. On seed 91 the original, primary and full counts at the rim were 39, 36 and 37. Seed 111 retained 40. No centre or rim count fell from primary to full. Across 136 seeds the view check cost a net six local routes and four shortcuts compared with identical growth without it.

### Travel between anchors

Each row uses the same two resolved primary node IDs in all three searches for each seed. The vehicle column includes local streets and lanes. The last column measures the additional effect of admitting walking links. Distances are means in metres over the 136 seeds.

| Endpoints | Primary | Vehicle | Walk | Saved vs vehicle |
| --- | ---: | ---: | ---: | ---: |
| Overlook to lower junction | 512.45 | 512.20 | 456.43 | 55.77 |
| East spur to lower junction | 493.30 | 493.22 | 438.48 | 54.74 |
| West ridge to valley | 348.11 | 312.05 | 251.04 | 61.01 |
| East spur to west ridge | 590.86 | 553.79 | 434.89 | 118.90 |

The 2,889 links saved a mean 124.94 m at insertion, with minimum saving 60.006 m and minimum detour ratio 2.10009. A separate double-precision all-pairs check agreed with distances from every anchor to within 0.22 mm. Every primary chord retained its endpoints, elevations and class.

Seed 42 has 41 local routes, 17 local loops, 24 walking links and 12 stairways. The 120 nodes and 162 edges span 4,527.75 m including 865.64 m of walking links. There are 567 steps in 43 flights. The long western stair drops 14.05 m over 46.99 m of horizontal run. The overlook walk falls from 494.97 to 441.48 m. The trip from the east spur to the lower junction remains 513.55 m to the nearest centimetre.

## Performance and memory

On a Ryzen 5 7430U with integrated Radeon graphics and Mesa 26.3.3, the 136-seed CPU survey averaged 216.11 ms versus 153.38 ms for primary roads. The added cost comes mainly from pedestrian search, stair fitting and a larger set of integrated grade constraints. Mean host costs in milliseconds follow.

| Base | Primary | Guidance and depth | Growth | Access analysis | Passage fit | Stair fit | Integration | Terrain mesh | Road mesh | Stair mesh |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 13.43 | 113.11 | 3.62 | 6.88 | 12.23 | 3.30 | 14.09 | 36.01 | 5.10 | 8.06 | 0.24 |

An instrumented Release run used the real observer, scene, diagnostics and frame timing on a visible, focused Wayland desktop at 1920 × 1080 with VSync requested and the 60 FPS limiter. Interval is elapsed time between successive returns from EndDrawing. CPU is main-thread time in the update and draw loop. Swap and sleep are wall durations. OpenGL elapsed queries surround only the scene. The clocks overlap.

| Activity | Frames | Mean interval | Median | p95 | Max | Mean CPU | Swap | Sleep | Mean GPU |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Local walk | 300 | 16.76 | 16.73 | 16.98 | 17.36 | 0.48 | 0.37 | 15.94 | 1.50 |
| Ascent | 1,399 | 16.77 | 16.74 | 17.04 | 17.48 | 0.50 | 0.35 | 16.00 | 1.42 |
| Descent | 1,400 | 16.75 | 16.73 | 16.80 | 17.50 | 0.48 | 0.32 | 16.02 | 1.86 |
| Flight | 300 | 16.77 | 16.75 | 17.04 | 17.31 | 0.52 | 0.37 | 15.97 | 1.36 |
| Seed change | 4 | 202.69 | 192.61 | 242.92 | 242.92 | 199.41 | 0.40 | 0 | 1.68 |

The 3,399 ordinary frames averaged 16.76 ms, with 1.60 ms mean scene GPU time. The [primary baseline](ROADS.md#timing-boundaries-and-hardware) measured 16.78 and 1.27 ms on a different route. The limiter, instrumentation and compositor affect these measurements. They do not establish spare GPU capacity.

In a separate hidden XWayland run, 48 synchronous rebuilds averaged 208.52 ms through return including old scene disposal. Median was 205.72 ms, p95 238.48 ms and maximum 334.27 ms. Upload submission averaged 1.15 ms and subsequent GPU synchronization 0.10 ms. Five simulated partial upload failures retained the prior scene. Including comparisons, recovery and shutdown there were 491 mesh uploads and 491 releases. Peak process RSS was 119.84 MiB in that run and 138.80 MiB in the fullscreen run.

Seed 42 estimates from vector capacities and mesh payloads on 64-bit Linux are 160,528 bytes for the expanded graph, 57,344 for the field survey, 217,416 for the temporary corridor index, 161,281 for stair contact, 265,356 for the step mesh and 9,319,956 for terrain and road meshes. Walking route storage of 22,656 bytes overlaps graph profiles. The primary graph and original heights also remain resident. The integration arrays for projections, blends, pavement and heights require about 16.1 MB before touched vertices and constraints. Replacement briefly retains both generations. Allocator and driver overhead are outside these estimates.

## Limits and influences

The one-metre grid can facet tight shoulders and leave a small exposed lip at a stair pad. Steep banks and the finite patch boundary remain visible. Flights are straight. Approach ramps, aligned landings and the continuous contact model do not provide doglegs or overhead crossings. The ray test samples terrain and contact at fixed directions. Unseen seeds may still lose a view or fail a route. Regeneration visibly pauses movement.

[Chen et al.](https://www2.cs.uh.edu/~chengu/Publications/streetModeling/street_modeling.html) motivated undirected orientation guidance. Separating growth priorities from local acceptance follows Parish and Müller, *Procedural Modeling of Cities* (2001). [Galin et al.](https://perso.liris.cnrs.fr/egalin/Articles/2010-roads.pdf) informed the directional cost and terrain fitting used by the primary roads. Short branches use local tracing to bound work. The discrete sites, greedy order and limited attempts can miss useful routes.
