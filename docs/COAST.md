# Coastal geography

The default `--coast` scene surrounds the [built district](BUILDINGS.md) with an inland sea. On seed 42 try the opening over the roofs at (−70, 101), the landing at (−72.6, 11.3) and the quay at (120, −210). These are X and Z in metres. Zoom in above the roofs to separate the port from the hills behind it. Fly out over the channel and turn back to see the town between two ridges.

## Geography and scale

Hiroshima's [guide to Onomichi](https://dive-hiroshima.com/en/feature/cruise-onomichi/) gives a channel width of about 200–500 m. The [transport bureau map](https://wwwtb.mlit.go.jp/chugoku/content/000044325.pdf#page=1) and the [Coast Guard's aerial view](https://www1.kaiho.mlit.go.jp/shoshi/tsuiho/pdf/103/103-2023-06.pdf#page=10) show development on both banks, long stretches of quay and an irregular entrance. The fairway occupies only part of the water. A [seawall walk](https://dive-hiroshima.com/en/explore/4673/) runs along the urban shore. The city describes views from [Senkoji Park](https://www.city.onomichi.hiroshima.jp/site/onomichikanko/1316.html) on a 144.2 m hill and from the [283 m Mount Takami](https://www.city.onomichi.hiroshima.jp/site/onomichikanko/1249.html) on Mukaishima.

The game uses fictional contours, shorelines and architecture. The port across a roughly 406 m reach at X = 0 provides a scale reference. The residential overlook is lower and closer to the roofs. A gap to the geographical west of the port reveals a second stretch of water. Cool haze separates the ridges. Deep blues and turquoise shallows exaggerate the difference between open water and the sheltered edge. No map data or photograph is part of the meshes or shaders.

Y points up. Geographical east is −X and north is +Z. Local district east is +X and local north points down the valley toward −Z. Sea level is Y = 0 throughout.

| Area | Extent and access |
| --- | --- |
| Detailed district | X and Z from −200 to 200 m. The original 1 m grid, roads, stairs, terraces and buildings retain their seed and contact rules. |
| Walkable extension | From Z = −200 to a quay at −211 to −252 m. About 9,637 m² of additional deck before edge insets. The waterline bends for about 463 m across the district. |
| Flight | X from −199.7 to 199.7 m and Z from −495 to 199.7 m. The camera can rise to Y = 380 m and descend to 0.30 m above open water. |
| Scenery | Land reaches ±6.6 km on both axes with visibility fading over the last kilometres. The neighboring hills, outer quays, breakwater, opposite port and islands are scenery. |

## Building the shore

[Regional generation](../src/region.cpp) samples four static rings at 5, 15, 30 and 60 m, ending at 600, 1,500, 3,300 and 6,600 m from the origin along each axis. Each inner edge splits the adjacent triangle into a fan at every finer vertex. The rings agree on boundary heights and normal sampling distances. Entirely submerged triangles are omitted. On the landward sides the constructed field supplies both edge heights and gradients. The gradient influence falls away over 39 m and the heights blend into the neighboring valleys over 210–290 m. The avenue continues as a painted tram reservation with bends and rounded ends outside the road graph.

The southern edge meets a level apron at Y = 2 m. The [quay profile](../src/waterfront.hpp) defines the coping, wall panels down to Y = −3 m, contact and the water shader's distance attribute. The promenade is about 3.2–5.8 m wide perpendicular to the wall in the walkable area. Two 3 m paths start at the seaward sidewalk. The generator searches each half of the shop row for a clear projection, favoring broad openings and straight sections of wall. F3 gives both X coordinates. Walk toward −Z from the tram avenue at Z = −172.

The observer slides along the inside of the raised coping. The clearance test includes corners under the 0.30 m footprint. Outside the grid, lot queries return no candidates. Within the flight corridor, `ground` supplies the apron or sea datum and flying adds clearance over the lip. Tab saves and restores the walking view. C hides the coast and F10 compares the original terrain. Both preserve an outlying coastal pose while the smaller field is active. R explicitly resets the current view.

Twenty-seven oriented ridges with different heights, widths and bearings form the maritime relief. Seeded coordinate offsets, smaller shoulders and rounded saddles join or separate them. A protected channel and oblique strait keep the port accessible by water. A graded valley behind two reclaimed benches supports clustered roof silhouettes, warehouses and a stack. The quay layout and main ridge bearings stay fixed across seeds. The opposite settlement has no collision or interiors.

Regional relief uses the same smoothed lattice with bounded weighted interpolation. The fixed channel bed at X within ±400 m and Z from −330 to below −200 m bypasses relief noise. The district keeps its original interpolation and triangulation so rounding in distant scenery cannot affect routing or walking.

## Water, air and depth

A static sheet extends to ±10.5 km. The mesh stores sampled depth, proximity to the quay and a shelf mask. [Water shading](../assets/shaders/water.frag) bends six directional waves with wind variation and filters their slopes using screen derivatives. The perturbed normal controls view-dependent sky color and specular light. The geometry stays level, so the waterline never opens under a wall. The reflection is approximate and omits individual buildings. There is no tide, simulation grid or extra scene pass. The double-precision clock advances with active simulation time. Integer phase rates meet again at 128 seconds.

The sky reconstructs a world direction from the same camera basis, aspect and vertical FOV. Land and architecture use an exponential haze coefficient of 0.00052 per horizontal metre and a cooler middle distance. Land reaches the sky color at 6 km and water at 7.8 km. One depth buffer covers the whole scene. The far plane is 11 km. The near plane stays at 0.18 m at street level and rises gradually to 4 m high above the buildings. Standalone comparisons retain their original projection and fog.

## Visibility and checks

For the built coast, the generator chooses a reset position from twelve points downhill from the terrace. Candidates need a clear walk from the terrace center. The generator ranks them by 21 approximate sightlines over the built lots. No parcel is removed. F3 still reports the separate district test toward the lower plain.

Run [coast-metrics](../tests/coast_metrics.cpp) with the [Release commands](../README.md#graphics-checks-and-limitations). The survey checks matched boundary edges, triangles, channel clearance, routes, building access, both walks to the quay and the walk to the lookout. It samples ground and tests the triangles of buildings, retaining walls, property boundaries, stair guards, street hardware, local [plants with masked foliage](VEGETATION.md#photographic-openings) and individual [cable envelopes](INFRASTRUCTURE.md#photographic-openings) toward 41 points on the water at Z = −420 and 41 elevated targets at Y = 32, Z = −630. These measure openings through the foreground. Separately, 41 vertical slices through the regional mesh test water passages to Z = −1,300 and higher silhouettes behind earlier ridges in three depth bands. Counts describe directions, independent of camera crop.

In a massing survey over seeds 0–135 and 300–311 the selected lookout exposed 30–41 water targets. Some stairways were completely enclosed. On seed 42 the terrace center, rim, selected lookout, long descent, landing and basin exposed 26, 25, 40, 20, 18 and 41 respectively. Each seed had at least three open passage directions and at least 26 directions with overlapping relief.

Across the same 148 seeds, the finished streets retained every lookout count. On 42 all six water counts held. A local projection check restored two directions on the descent on 8 and one on the landing on 122. Both views now admit seven. The two stair counts also matched the earlier massing survey on 22, 67, 111, 305 and 311.

Comparing against the earlier detailed buildings isolates several changes. On 68 two apartment balconies and their trim already narrowed the landing view from 16 directions in the massing survey to 14. On 72 the last direction grazed the side trim of an upper storey and was already closed. Both counts persisted with the new boundaries. On 123 the descent fell from 37 to 36 because a ray meets a stair guard footing just 14 cm above its base. The other 36 directions still reach open water.

Adding street hardware and conductors preserved every lookout and elevated shore count across the 148 districts. Three water counts changed from the detailed district with walls. At the landing on seeds 51 and 66 a conductor reduced four directions to three. On the descent on 109 a pole reduced five to four. No opening lost its last direction.

Adding vegetation preserved every water and opposite-shore count at all six stations across the same 148 districts. The stair landing here is at 45% of the run. The roof survey uses the middle landing. Regional crowns contribute to the distant silhouette and are outside the target paths in this sample.

## Cost

These measurements isolate the coastal meshes before planting. See [vegetation costs](VEGETATION.md#cost) for the complete scene.

The four land meshes, port and water add six static mesh submissions. Seed 42 adds 312,271 triangles and 6.9 MiB of vertex and index data before driver overhead. With plain building massing on a Ryzen 5 7430U, the 148-seed Release survey averaged 126 ms for regional generation and 411 ms for complete CPU construction, compared with 297 ms for the district alone. The p95 was 452 ms. Seeds 55, 102 and 305 exceeded 500 ms, with a maximum of 613 ms. Rebuilding is synchronous. F3 shows generation time and submitted triangles. GPU timings require a separate measurement.

See [street infrastructure timings](INFRASTRUCTURE.md#cost) for the current coast and [detailed architecture timings](BUILDINGS.md#cost) for the district with boundaries alone. For comparison, a focused 1920 × 1080 Release run with plain massing on the integrated Radeon under native Wayland used the 60 FPS limiter, VSync request and statistics overlay. OpenGL elapsed queries covered scene drawing. Timestamps isolated the land and port meshes and the water pass. Intervals include presentation and sleep.

| View | Frames | Mean interval | p95 | Mean scene GPU | Land and port GPU | Water GPU |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Commercial avenue | 240 | 16.76 ms | 16.84 ms | 2.70 ms | 0.17 ms | 0.07 ms |
| Local street | 240 | 16.77 ms | 17.04 ms | 2.99 ms | 0.43 ms | 0.10 ms |
| Stair ascent | 724 | 16.76 ms | 17.01 ms | 2.42 ms | 0.17 ms | 0.08 ms |
| Stair descent | 723 | 16.77 ms | 17.05 ms | 3.63 ms | 0.27 ms | 0.15 ms |
| Promenade | 240 | 16.77 ms | 17.04 ms | 1.86 ms | 0.39 ms | 0.29 ms |
| Lookout | 240 | 16.77 ms | 17.04 ms | 2.96 ms | 0.43 ms | 0.34 ms |
| Flight | 240 | 16.77 ms | 17.04 ms | 3.15 ms | 0.85 ms | 1.24 ms |
| Low over water | 240 | 16.75 ms | 16.80 ms | 3.08 ms | 0.34 ms | 1.68 ms |
| Regional panorama | 240 | 16.78 ms | 17.08 ms | 3.08 ms | 0.92 ms | 0.83 ms |

The 3,127 exploration frames averaged 0.64 ms on the main thread and 2.92 ms on the GPU. Peak process RSS reached 172 MiB, including driver allocations. Four separate frames with seed changes averaged 401 ms.
