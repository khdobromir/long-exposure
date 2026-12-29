# Overhead wires and street fixtures

On seed 42, look uphill from (0, −81) for three conductors turning above a lower pair of cables. Follow the thinner drop from the transformer pole to the upper corner of a house. On the tram avenue, look along the rails from (−70, −171) and then back from (76, −175). Crossing between the shops opens the view toward the channel again.

## Ownership and placement

[Street construction](../src/infrastructure.cpp) runs once after [buildings, yard walls and stair edges](BUILDINGS.md) have settled. The final walls along pedestrian shortcuts follow the network. A wall sample must clear a mirror base by 2.4 m and other supports by 1 m. The layout owns the [network](../src/infrastructure.hpp), the chosen lookout and the two quay paths. Support IDs index the compact array. Each span names two supports or a support and a site. It stores both attachment positions, physical radius, sag and subdivision count. Variation uses the district seed, street positions and existing lot IDs. The walk, drawing order and comparison settings never participate in placement.

Both built scenes use this layout. [Planting](VEGETATION.md) checks the completed network, including the sagging segments. G leaves the network in place. H changes facade geometry and retains equipment on the common wall volumes. C switches the coastal surroundings. N, the M preview, B, P and F10 remove the built layer and its contact while active. Standalone terrain, road, street and parcel scenes have no utility layer. The authored district has separate dimensions and construction.

The planner follows the best continuation of the same street class within about 33 degrees of straight ahead. It measures distance along the combined polyline, including short sections between junctions. Nominal spacing is 25 m on larger streets and 22 m on small ones. A run keeps its last successful side. Each station tries seven offsets up to 6 m along each verge. Residential poles stand 0.64 m beyond the nominal edge, or 1.32 m at stairs. Short foot routes and some passages stay open.

Local queries use the parcel grid. Candidates must fit the ground, clear roads and gates with room for a walking disc, and stay outside walls, stair guards, the protected terrace and quay paths. The base samples a three by three footprint and extends 17 cm into the ground. Shafts remain vertical. Utility supports keep 8 m separation. A mirror needs 3 m. Obstructed sight triangles at narrow junctions nominate mirror positions and the two approach directions orient each face.

Neighbouring supports connect along a run up to 37 m apart. Runs meeting at a junction can tap the lower bundle within 27 m. A support accepts up to four links. Failed spans can split a run. Isolated candidates disappear or become small lamps. Separate local circuits are intentional. This visual network has no electrical simulation.

## Scale and attachments

The stacked circuits and suspension fittings take cues from [Kansai Transmission and Distribution](https://www.kansai-td.co.jp/application/collocation/pdf/tele_equip.pdf#page=4) and [Japanese railway construction guidance](https://www.mlit.go.jp/tetudo/content/20240315interpretation.pdf#page=23). All dimensions below are artistic choices in metres.

- A concrete pole tapers from 0.34 m diameter to 0.184 m. The standard height is 10.05 m. Shorter 8.60 m poles can carry crossarms and 7.61 m poles carry the lower lines. Three ceramic seats keep the phase order around bends. Transformers favour full-height junctions, with bands, terminal boxes, jumpers and spare cable loops.
- Communication cables run at 6.85 and 7.32 m. Drops leave a separate band at 6.24 m or 24 cm lower. A support serves at most two lots. A street-facing upper corner must be within 18 m, clear of the balcony, and approached from in front. The bracket stands 26 cm out from the wall, 1.62 m above the first storey. The short conduit occupies the solid end of a window bay. Single-storey buildings, offices and apartments omit these fittings.
- A lamp projects 1.04 m from a distribution pole, 1.84 m on the avenue and 0.72 m from an independent post. The lenses are daylight geometry. Mirrors have a convex face, an orange rim and a view-dependent approximation of sky and street colours. They cannot show actual traffic or scenery.

For horizontal distance D, the main bundle uses a sag of 0.00105 D² clamped to 0.13–1.05 m. The second cable takes 78% and power lines 57% of that sag. Drops use 2.4% of their run. At fraction t the height is the interpolation between the actual ends minus 4 × sag × t × (1 − t). The planner tests the lowest point of the curve and samples the horizontal run every 42 cm or less. Drops can skim the raised corner of a pad, so their maximum step is 10 cm. Tests cover final walking contact, expanded building solids including projections, nearby supports and the tram reserve. The centreline must clear the walking surface by 3.45 m at each sample and by 5.05 m on vehicle routes including a 28 cm margin. Optional strands can be omitted.

An independent check follows the straight segments between rendered vertices. It measures centreline height above the same walking surface, including pads and the smooth stair profile. Its rejection limits are 3.30 m overall, 4.90 m over roads wider than 2.2 m and 5.49 m over the track corridor. Across seeds 0–135 and 300–311, sampling at most 20 cm apart gave minima of 3.468, 5.066 and 5.524 m. At 2.5 cm spacing they were 3.467, 5.066 and 5.524 m. These are sample minima. They exclude the cable radius and cannot guarantee continuous separation from every trim triangle.

## Tram avenue

The procedural tram edges share a straight, level axis at Z = −172. The planner reads the axis from the graph and stations the entire 400 m corridor once. [Track dimensions](../src/roads.hpp) feed both the contact builder and the two rail expressions in the staged terrain shader. Each track centre is 1.62 m from the axis and its rails are 0.72 m either side.

Pairs of 7.4 m steel masts stand 6.55 m off the centreline. Each pair can move up to 14 m along the avenue in half-metre steps to clear side streets and entrances. If neither side of the search yields a clear pair, regeneration fails and the current scene stays active. Cross wires start at 7.1 m and dip 0.84 m. Hangers interpolate the actual segmented cross wire at each track centre. Contact runs from clamp to clamp at 5.55 m above the rails with a 26 mm dip. A separate feeder on the shop side supplies selected service drops. Lamps alternate sides. The last pairs stand 1–6.5 m inside the detailed boundary in the surveyed districts. Wires end at these fittings. The distant painted continuation has no supports.

## Drawing and contact

[Hardware](../src/utility_mesh.cpp) uses indexed rings and boxes with the shared opaque architecture material. The [vertex shader](../assets/shaders/wire.vert) expands paired vertices along a projected normal. The normal attribute holds the world tangent. Its homogeneous projection avoids dividing by the depth of a point behind the camera. Both adjoining segments share the same vertex pair. The [fragment shader](../assets/shaders/wire.frag) filters both edges across a 0.82 pixel half-width. A strand narrower than a pixel loses opacity as its projected diameter falls. Radii range from 12 mm for a drop to 25 mm for a bundle.

The renderer draws the two-sided ribbons after water, with atmospheric attenuation and depth tests against opaque geometry. Depth writes stay off for coverage blending. Overlapping strands blend in batch order. Fine hardware, very oblique wires and distant roof edges can still shimmer in motion. No camera movement rebuilds a mesh. Each batch stays within the 16-bit index range.

Walking and low flight resolve a 0.30 m disc against nearby shaft radii. Sliding preserves tangential motion. Flight clears a shaft above its tip plus the observer radius. Restoring occupied terrain resolves the saved walking position and lifts a flying observer as necessary. Cables and small fittings have no contact. A close flight can pass through an arm or transformer.

## Photographic openings

The planner projects a continuous band toward the channel from the terrace, the selected lookout and three positions on the longest stair. The upper approach, the point 45% up the run and the middle landing can have very different foregrounds. Protecting the level landing as well as the slope keeps close shafts out of the opening where a walker can stop. Nearby poles can move, lose their crossarm or disappear. Further down, the opening can favour a lower crown or omit a tank. Placement never tests the individual survey directions.

The [district](BUILDINGS.md#sightlines) and [water](COAST.md#visibility-and-checks) surveys intersect the actual hardware triangles in bounded groups. Each wire gets its own octagonal tube along the rendered segments. These are geometric hits at physical diameter. A distant hit can be only a fraction of a pixel. Air between strands stays open. Across 148 seeds, the water survey lost one direction in each of three districts, with no change to any lookout. The shorter district rays more often meet poles near the street they target.

## Cost

This comparison isolates street infrastructure before planting. See [vegetation costs](VEGETATION.md#cost) for the current full scene.

Seed 42 has 168 distribution poles, 30 tram masts, 95 lamps, nine mirrors, 64 transformers and 75 service drops. The 734 spans total 15,208 m, counting parallel conductors individually. Three hardware batches and one wire batch add 166,171 vertices and 115,826 triangles. The full coastal scene goes from 1,048,011 triangles in 32 mesh submissions to 1,163,837 in 36. Across 148 districts the added geometry ranges from 82,730 to 140,766 triangles in three or four submissions.

A Release comparison on a Ryzen 5 7430U with integrated Radeon graphics used mains power and the same 148 seeds in order. Each version first built 16 other districts. CPU times cover both resident building variants and the coast through mesh construction, excluding audits and upload.

| CPU generation | With walls | With walls and utilities |
| --- | ---: | ---: |
| Mean | 481.88 ms | 483.09 ms |
| Median | 477.45 ms | 480.75 ms |
| p95 | 523.75 ms | 524.39 ms |
| Maximum, seed 305 | 688.67 ms | 693.43 ms |
| Seeds above 500 ms | 23 | 23 |

Planning averaged 16.44 ms, including the lookout and quay choices previously made during regional generation. Equipment and cable meshes took 5.28 ms together. The complete architectural phase rose from 57.49 to 79.07 ms and the regional phase fell from 128.66 to 120.67 ms. Other generation phases also varied between runs. The 1.21 ms difference in total means is specific to this pair of measurements.

Both versions ran fullscreen and focused at 1920 × 1080 on native Wayland with a 60 FPS cap, VSync requested and the statistics overlay enabled. The nine routes cover streets, stairs, water and aerial views. The thirteen include four more architectural views. The five additional pans cover the tram avenue, sky, residential wires, a close span and a panorama. Each row gives the district with walls followed by the same district with utilities, in milliseconds.

| Routes | Frames per run | Mean interval | p95 interval | Mean scene GPU |
| --- | ---: | ---: | ---: | ---: |
| Nine | 3,129 | 16.743 → 16.745 | 16.769 → 16.772 | 3.892 → 4.112 |
| Thirteen | 4,089 | 16.743 → 16.745 | 16.769 → 16.772 | 3.789 → 4.003 |
| Five additional | 1,200 | 16.742 → 16.747 | 16.768 → 16.778 | 3.447 → 3.703 |
| All eighteen | 5,289 | 16.743 → 16.745 | 16.769 → 16.773 | 3.711 → 3.935 |

Across all eighteen routes, main thread CPU averaged 0.648 and 0.565 ms. The longest ordinary intervals were 17.414 and 17.405 ms. Peak process RSS rose from 206.98 to 211.27 MiB. OpenGL timestamps put buildings and walls at 1.067 and 1.065 ms. Hardware took another 0.199 ms and wires 0.024 ms, both included in the scene total. Intervals include frame pacing. These capped runs measure application timing and cannot establish maximum throughput or physical scanout.

Synchronous seed changes still interrupt movement. Four visible replacements averaged 448.08 and 460.58 ms between frame completions, including 10.09 and 13.53 ms of upload submission. The first upload in each run was the most expensive. Across twelve separate hidden rebuilds, submitting the hardware and wire meshes alone averaged 1.06 ms.
