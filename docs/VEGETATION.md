# Gardens, banks and woodland

The district is in early summer. On seed 42, look down the long western staircase, turn uphill below its first trees, then walk between the houses toward the open tram avenue. Press G to compare the same view with planting hidden. V controls VSync.

## Where plants grow

[Placement](../src/vegetation.cpp) runs after the final ground, terraces, houses, gates, guards and [utility network](INFRASTRUCTURE.md) are known. A local plant records its base, ground elevation, height, crown radius, family and identity. The upper 32 bits of the identity hold the district seed. The lower bits derive from a candidate slot on a site, stair, hillside cell or street. Rejection does not renumber later slots. Geometry and summer colour use those identities independently of the observer. This leaves room to change foliage without moving the roots. There is no seasonal cycle.

- **Gardens** favour older hillside homes. A tree can occupy the rear garden or a side pocket. Clipped hedges, loose shrubs and pots vary independently on either side of the entrance. Only the owning site can use a terrace, and pots require one. Commercial fronts and architectural view gaps stay open.
- **Banks** follow stair flights, shoulders, retaining edges and gaps along lanes. Small herb clusters break up the verge. Two passes over irregularly spaced hillside samples use elevation, slope, land use and two scales of noise to cluster trees and shrubs. A smaller tree may fit where the first choice fails. Planting thins toward the avenue and stops short of the tram corridor.
- **Woodland** uses samples on the existing regional land rings, 210–2,700 m from the origin along the dominant horizontal axis. It skips low ground below 8 m, steep faces and the settlement strip. Each canopy group is a pair of folded sprays with ten vertices and eight triangles. These groups describe distant forest cover. Counting them as individual trees would inflate the local population.

The planner indexes nearby obstacles on the 8 m parcel grid. It samples final contact at the base and checks a three-by-three footprint for trees off terraces. Crowns may overlap one another. Feet must clear neighbouring trunks, routes, gates, stair returns and walls. Building solids include roof projections, with extra room for wall fittings. The tests use the chosen radius and a height allowance of 1.08 times the nominal height. Tall crowns can reach over pedestrian paths.

Support checks allow for shafts, crossarms, transformers, mast arms and lamps. Mirrors get additional clear space. For each nearby cable the planner follows the same sagged line segments used to draw it, checking horizontal separation and height together. The lookout approach and both waterfront paths stay open.

Hedge spacing and cut height vary together by garden side. Plants beside a mailbox allow another 15 cm of clearance. After the verges, a final pass scatters low shrubs and herbs in irregular groups around the upper terrace, outside the central 4 m and up to 22 m beyond its radius. Smaller herbs can fit where a shrub would interrupt a view. These trials use the same ground, clearance and sightline checks as other plants. The nearest regional woodland has narrower crowns and more groups, tapering to normal spacing by 355 m.

## Shape and material

[Mesh construction](../src/plant_mesh.cpp) distinguishes rounded evergreen broadleaf trees, spreading deciduous crowns, narrow evergreens and layered pine-like forms. The trunk flares below grade, tapers through a first fork at 24–37% of height and bends toward its tip. Angled branches carry clusters of folded leaf surfaces. The narrow trees keep a vertical silhouette and the pines have shallow tiers.

A cache holds 32 shapes per tree family and per shrub or hedge family. Stamping rotates each shape and scales its height and spread, correcting normals for the change in aspect. Bark ring offsets scale with height independently of crown spread. Pots and herb clumps use their own geometry. Static indexed batches hold at most 65,536 vertices. Movement and drawing do not rebuild them.

The 256 × 256 leaf mask grows 29 branching shoots with elliptical leaves. Red carries coverage, green varies brightness and blue marks occasional flower accents. The [vegetation shader](../assets/shaders/vegetation.frag) samples a clamped, trilinear mip chain, discards coverage below 0.40 and shades both sides with soft directional light, transmission and distance haze. Bark has separate grain. Seasonal material tags distinguish deciduous crowns from evergreen forms; each uses the same leaf cutout mask for visible fragments, cast shadows and offline sightline checks. [Lighting](LIGHTING.md) explains the colour response. Solid fragments write depth after the water and before the blended cables. Culling is restored after the pass.

The [terrain shader](../assets/shaders/terrain.frag) adds colour variation on banks and fades fine grass detail with pixel footprint. A separate, bilinearly filtered 400 × 400 single-channel texture stores the strongest local contact darkening at each metre, excluding herbs. It affects local ground and upward-facing development surfaces when planting is visible. This approximates contact under the plant and casts no directional shadow.

## Movement and comparisons

The walking disc retains its 0.30 m radius. It slides around an upright trunk of radius 2.1% of tree height. Low flight uses the same obstacle up to 61% of tree height plus camera clearance. Vertical recovery can lift the view clear. Branches, leaves, hedges, pots, other low plants and distant woodland have no collision.

G switches the resident vegetation, contact shading and trunk lookup together in both built scenes. Re-enabling contact settles the active and saved views. H keeps the gardens with either facade setting. C removes the regional cover with the coast while keeping local trees. N and the M preview hide the built layer and its plants. B and P rebuild the chosen district layers. F10 suspends the district on the original terrain. Seed changes rebuild the scene while preserving the vegetation preference.

## Photographic openings

The planner protects continuous angular intervals from the terrace centre and rim, the lookout, the upper stair approach and two intermediate stair stations. It projects house walls onto the relevant city and coastal target planes, leaving space through gaps and under high branches. A separate upward band protects the skyline. A close crown must also fit within an angular size limit.

The [building](BUILDINGS.md#sightlines) and [coast](COAST.md#visibility-and-checks) surveys keep their own origins and targets. [The offline ray check](../tests/vegetation_checks.hpp) rejects distant or out-of-bounds candidates, builds the same local triangles, tests wood and other solids directly and interpolates leaf UVs with barycentric weights. It checks a single base-level texel at the shader threshold. Filtered mip levels can close small holes or thin distant edges on screen. The surveys measure geometric openings independently of the camera crop.

Across seeds 0–135 and 300–311, the original planting pass preserved water, opposite-shore, low district, elevated and sky counts. The [closer frontages and passage walls](BUILDINGS.md#sightlines) keep water, shore and sky counts intact with small changes to the lower and elevated views. Some steeper rays hit a foreground plant before a second roof. The effect is strongest on the terrace rim. Open banks remain visible between groups. At close range the folded surfaces and repeated hedge spacing can be apparent, and fine edges can shimmer in motion.

## Cost

The Release [vegetation survey](../tests/vegetation_metrics.cpp) counts local plants and regional groups separately. It checks identities, placement, clearance, indices and vertex attributes. See the [build and survey commands](../README.md#graphics-checks-and-limitations).

On seed 42 the district has 712 broadleaf, 385 deciduous, 163 narrow evergreen and 266 pine-like trees. Of the 1,526 trees, 1,029 reach at least 6 m. There are also 4,911 shrubs, 553 hedge elements, 190 pots and 4,203 herb groups. With 13,558 regional canopy groups, the vegetation adds 897,525 vertices and 841,882 triangles in 15 submissions. The full coastal scene submits 2,010,161 triangles in 51 meshes. Across 148 districts there were 1,180–1,770 trees and 13–16 extra submissions.

Serial Release CPU construction on a Ryzen 5 7430U averaged 473.75 ms across 148 districts. Median was 468.76 ms and p95 was 516.73 ms. Of those districts, 22 exceeded 500 ms before upload. Seed 305 took 671.45 ms. A separate rebuild of that district spent 334.70 ms on primary roads alone. Mean regional time fell from 119.94 to 64.19 ms after simplifying relief sampling. Buildings and equipment went from 60.34 to 57.17 ms. Plant placement, local mesh construction, ground contact and woodland averaged 24.49, 31.70, 1.53 and 12.11 ms respectively. Together they cost 69.84 ms, up from 66.07 ms.

With integrated Radeon graphics, mains power, native Wayland, fullscreen 1920 × 1080, the diagnostics overlay, VSync requested and a 60 FPS cap, the same 18 routes gave the following results. The stair runs end by distance, so their frame counts vary slightly.

| Measurement | Original planting | Refined streets and gardens |
| --- | ---: | ---: |
| Ordinary frames | 5,288 | 5,285 |
| Mean interval | 16.760 ms | 16.789 ms |
| Maximum interval | 17.679 ms | 17.473 ms |
| Mean scene GPU | 5.235 ms | 5.502 ms |
| Mean plant GPU | 1.066 ms | 1.110 ms |
| Peak process RSS for the run | 268.72 MiB | 275.48 MiB |

Six additional walks and pans along passages, shops and garden walls averaged 16.772 ms per frame and 5.047 ms on the GPU. Across all 33 routes, including nine vegetation views, none of 8,885 ordinary intervals exceeded 18 ms. Four separate synchronous seed changes averaged 466.03 ms between frames including 19.99 ms of upload submission. The cap and variable clocks limit comparisons. GPU queries cover scene drawing only.

### First planting comparison

These historical measurements isolate the addition of plants before the changes to passages, frontages and regional sampling.

On a Ryzen 5 7430U, serial Release CPU construction averaged 529.71 ms against 485.77 ms without planting. Median and p95 were 527.25 and 564.47 ms. The slowest district was seed 305 at 741.51 ms. Placement averaged 22.66 ms, local meshes 30.23 ms, contact 1.50 ms and woodland 11.68 ms. These phases total 66.07 ms. Other generation costs varied between runs. Construction remains synchronous and 131 of 148 districts exceeded 500 ms before upload.

On integrated Radeon graphics, both versions ran the same 18 routes fullscreen at 1920 × 1080 on native Wayland with mains power, VSync requested, the 60 FPS cap and the statistics overlay. Each recorded 5,288 ordinary frames. Times are milliseconds.

| Measurement | With utilities | With utilities and planting |
| --- | ---: | ---: |
| Mean interval | 16.760 | 16.760 |
| Interval p95 | 17.006 | 16.901 |
| Maximum interval | 17.527 | 17.679 |
| Mean scene GPU | 3.914 | 5.235 |
| Scene GPU p95 | 5.217 | 6.714 |
| Peak process RSS for the run | 217.07 MiB | 268.72 MiB |

The plant pass averaged 1.07 ms on those routes and 1.58 ms on nine additional views of dense foliage, gardens and distant woodland. Ground shading runs in the terrain pass. Four separate seed changes averaged 518.87 ms between frame completions, including 18.33 ms of upload submission. Clocks varied with load. The capped intervals include waiting and do not establish maximum throughput.
