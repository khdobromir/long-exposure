# Coastal terrain

The original field remains independently explorable with `--terrain`. [The coast](COAST.md), [buildings](BUILDINGS.md), [parcels](PARCELS.md), [streets](STREETS.md) and [primary roads](ROADS.md) retain it for F10 and derive a second field for walking and rendering. All six share the coordinates and triangle split below. The storage figures here describe the original terrain alone.

## Working scale

The detailed field represents one 400 × 400 m district. In district coordinates X increases east, Z south and Y up. The horizontal origin is at the centre. These are local directions. For sunlight, climate and geographical maps use a half-turn about Y, with geographical east = −X and north = +Z. This puts the channel south of the hills without changing the generated heights, yaw or seed. The northern plain is a reserved development area. The west ridge rises toward a residential overlook. An eastern spur peaks farther north, with a valley between the two hills.

`terrain::Grid` defines cell counts and spacing in metres. The default 400 × 400 cells at 1 m spacing require 401 × 401 heights including both boundaries. `Field` stores contiguous floats in row-major order, with X varying fastest. Sample (i,j) lies at (i × spacing − half_x, j × spacing − half_z). The constructor checks size and finite heights and caches both extrema. These values and the mesh builder work without a window.

## Authoring and generation

Edit [coast.cpp](../src/coast.cpp) to change the composition. [terrain.cpp](../src/terrain.cpp) evaluates continuous influences at grid vertices. Define S(t) as t²(3 − 2t) after clamping t to [0,1]. Its derivative vanishes at both ends.

1. Begin with a regional ascent of `uplift × S((z − foot)/(crest − foot))` above the plain. The reference rises 24 m between Z = −144 and 166.
2. Add each signed curve influence. A curve follows a cubic Bézier in X with four scalar handles. Its parameter increases linearly from 0 to 1 between the start and end Z. At each row, calculate the centre X and amplitude once. Multiply the signed peak rise by S along the approach to the peak and by reversed S on the descent. Across the row, multiply by `S(1 − abs(x − centre)/width)`. Width is horizontal half-width along X. Positive curves form ridges and shoulders, negative curves lower valleys. Overlap adds, so a curve need not coincide with a local extremum.
3. Add two bands of seeded value noise. Each uses four lattice values in [−1,1] with separable S interpolation. The 71 m band has weight 0.73. The 33 m band rotates coordinates by a 3–4–5 rotation and has weight 0.27. Its seed uses a fixed XOR offset. The default combined variation is bounded by 4 m before constraints. Set the last argument of `generate` to zero to inspect only the authored form.
4. Multiply total relief above the 2 m datum, including noise, by `S((z − foot)/65)`. The first 56 m of the district stays level across the full width. Apply terraces in declaration order. Each imposes an absolute elevation inside its radius, then blends back to the incoming height with S over its blend distance. A later terrace takes priority where it overlaps an earlier constraint. Keep terraces outside the plain to preserve it. The overlook at (−82,122) has a 6 m level radius at 51 m and a 36 m transition. Try the north and east edges for views of the plain.
5. Check the resulting field and compute mesh normals from the final heights. Smooth falloffs and broad noise bands do the smoothing. No iterative relaxation or global solve is needed.

Keep start < peak < end, width positive, terrace radius nonnegative and blend distance positive. Widen a feature to reduce its grade at a fixed rise. Large height corrections over a narrow terrace blend can create a steep ring. Check both the slope map and the view from eye height. To halve resolution at the same scale, use `Grid{200, 200, 2}`. Feature coordinates remain in metres. Changing physical extent crops or extends the landscape. Revisit spawn, clip distances and feature locations for a different site.

## Seeds and rebuilding

The default unsigned 32-bit seed is 42. Each lattice value depends on its integer coordinates and seed through fixed unsigned mixing operations. Sampling consumes no shared state. Changing another curve cannot advance a random stream. Identical inputs reproduce heights in the same build environment. Floating-point results may differ across platforms, compilers or flags.

F5 advances one seed, F6 goes back, and unsigned arithmetic wraps. Simultaneous presses cancel. Rebuilds run on the main thread once per key press. The old field and buffers remain available until all new sections have uploaded. The observer keeps orientation and zoom. X/Z remain within bounds, with a clearance adjustment near new retaining walls. Ground eye height follows the replacement surface. Flight keeps absolute altitude within the new clearance limits. The saved return pose is also adjusted, including during lift or fade.

## Contact and derivatives

Use `grid.contains(x,z)` for the inclusive bounds test. `field.sample(x,z)` clamps finite coordinates to the edges and rejects nonfinite inputs. It allocates nothing for ordinary samples. On an interior grid line the positive-side cell wins. At a positive outer edge use the last cell at fraction 1.

Let u and v be cell fractions along X and Z. Corner heights A, B, C and D correspond to (0,0), (1,0), (0,1) and (1,1). The mesh uses triangles ACB and BCD, facing up. Both the query and renderer split along BC.

| Region | Height | Gradient multiplied by spacing |
| --- | --- | --- |
| u + v ≤ 1 | A + u(B − A) + v(C − A) | (B − A, C − A) |
| u + v > 1 | D + (1 − u)(C − D) + (1 − v)(B − D) | (D − C, D − B) |

Height is continuous, while derivatives can jump across triangle edges. `Sample::dx` and `dz` are dimensionless rise per horizontal metre. The geometric normal is normalized (−dx, 1, −dz). Grade is the gradient length. Multiply by 100 for percent or take atan and convert radians to degrees. `directional({x,z})` normalizes the supplied direction and returns its signed dot product with the gradient, with zero for a zero direction. The gradient points uphill. (−dz, dx) is tangent to a contour. Treat a near-zero gradient as having no preferred heading before normalizing either vector.

The observer queries `ground` after each horizontal displacement. This returns triangle height except at [stairs and their margins](STREETS.md#steps-and-contact), where a continuous walking profile covers the foundation. In the default scene an indexed [platform or gate](PARCELS.md) takes precedence. The renderer clips the same footprint out of the street-integrated triangles. The underlying triangle remains available through `sample`, including for the grade display. The walking eye is 1.65 m above grade. Standalone terrain flight stays 0.30–120 m above the local surface. The [coastal scene](COAST.md) adds quay contact beyond the lower boundary and allows flight to Y = 380 m. The original terrain has no overhead geometry. In the built district the observer also checks nearby architectural solids. The [graybox solver](ARCHITECTURE.md) relies on its own monotone Z profile and remains separate.

## Rendering and cost

[terrain_mesh.cpp](../src/terrain_mesh.cpp) partitions cells in blocks of at most 200 × 200. The pinned [raylib Mesh](https://github.com/raysan5/raylib/blob/02566453880e06bec97f5b8160fa6fe1e98397ca/src/raylib.h) uses unsigned short indices. Each full block has 40,401 vertices. Sections share boundary coordinates and use the same global finite differences for lighting normals, centred internally and one-sided at outer edges. The shader interpolates and renormalizes them. F2 slope uses this smooth estimate with soft transitions at 5%, 15% and 30%. F3 reports geometric grade at the eye's X/Z. F4 uses height derivatives to scale line widths and fades unresolved intervals. F7 follows authored centres with depth-tested markers, including visible endpoints, peaks and protected areas.

For N samples, C curves and T terraces, generation costs O(N × (1 + C + T)) with O(N + C) storage. Mesh construction is linear and a query costs O(1). The four static sections submit 320,000 triangles, excluding debug markers. Default payload sizes assume four-byte floats and two-byte indices.

| Data | Bytes | Lifetime |
| --- | ---: | --- |
| 160,801 heights | 643,204 | CPU field |
| 161,604 positions and normals | 3,878,496 | GPU and temporary CPU staging |
| 960,000 indices | 1,920,000 | GPU and retained CPU vectors |

[DrawMesh](https://github.com/raysan5/raylib/blob/02566453880e06bec97f5b8160fa6fe1e98397ca/src/rmodels.c) checks the CPU index pointer to select indexed drawing. Each part keeps that vector alive and clears borrowed pointers before raylib frees the mesh. Rebuilding temporarily holds both generations. Counts exclude allocator capacity, handles and driver overhead.

F3 measures elapsed host milliseconds for field generation, section construction and upload calls. Upload timing can include driver stalls. Wall-clock frame intervals include presentation and sleeping. GPU execution time is unknown. A synchronous seed change can cost more than one frame.

## Limits and future consumers

In `--terrain` the finite patch ends visibly in the sky when viewed from above. Its single-valued surface cannot represent tunnels or overhangs. The untextured plain gives few distance cues, and the 120 m flight ceiling limits top-down coverage. Use contours and the grade legend for inspection. Curves must be single-valued in Z. There is no streaming or erosion.

The primary route planner checks intermediate heights and both sides of each corridor. It reserves the terrace and preserves the level plain during construction. F2 slope shows smoothed terrain grade, F3 ground grade uses the local triangle and F9 road grade displays the longitudinal design profile. The validation tool separately measures the directional grade on each crossed surface triangle. Future edits should update the authoritative field first, then refresh both sides of any affected mesh seam.

The separation of feature controls from surface detail draws on [Hnaidi et al., 2010](https://perso.liris.cnrs.fr/egalin/Articles/2010-terrain.pdf). [Galin et al., 2010](https://perso.liris.cnrs.fr/egalin/Articles/2010-roads.pdf) motivates directional terrain costs. [Chen et al., 2008](https://www2.cs.uh.edu/~chengu/Publications/streetModeling/street_modeling.html) motivates orientation queries. The implementation uses direct curve evaluation and local derivatives. See [research influences](ROADS.md#research-influences) for the routing model.
