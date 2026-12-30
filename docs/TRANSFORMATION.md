# Slowly changing buildings

A familiar district should be recognizable after the photographer returns.
The first changing architecture lives inside the already authored, conservative
building volumes. It adds visible three-dimensional details, not a city-wide
seed replacement or a colour pulse.

## Local time and identity

Each selected building has one stable feature keyed by its procedural site ID.
Its local period (210–390 simulation seconds) and phase offset come from that
ID. A cycle holds one form, eases over tens of seconds, holds the alternate
form, then returns. The quiet intervals matter: the camera can record a known
silhouette rather than racing every house at once.

Only the local clock advances. Within 18 m of the feature's actual geometric
center time runs at 2.5% of its distant rate. Between 18 m and 115 m the rate
smoothly increases to the ordinary one. Re-entering the neighbourhood does not
reset the transition. Aerial proximity is measured in three dimensions; being
directly above a roof does not necessarily mean standing beside it. Day rate,
season, weather and the traffic clocks do not drive these changes. Focus loss
pauses local time and a stalled frame advances at most 100 ms.

The system keeps its independent clocks through same-seed rebuilds and hidden
architecture comparisons. An explicitly different generated seed starts a
new set of identities. Use `--transform-seconds 120` to seek all local clocks
to the same comparison age while retaining their independent phase offsets.
This is a reproducible developer comparison, not a requirement for normal
exploration.

## Geometry and safety

Four small pieces change shape:

- A pitched roof can reveal a gabled dormer from within its existing slope.
  The emerging wall, window, tiled or standing-seam roof, eave and ridge have
  real vertices. The old opaque slope conceals the dormant form.
- A flat roof can grow a small louver bank from its protected rear deck.
  The addition avoids authored roof-access structures.
- Two timber balcony lattices slide from a stack into separated positions.
  Their frames and slats occupy the already established balcony guard envelope.
- A shop canopy unfolds a short striped fascia inside its existing awning
  clearance. The lower edge remains above its original collision limit.

Every endpoint is checked against the exact oriented rectangle and vertical
interval already emitted by `Building::solids`. The two endpoint positions
of each vertex interpolate in this convex volume, so it remains within that
same authority throughout the motion. If a candidate cannot fit, it is
omitted. Reserved view gaps stay empty; neither roofs nor exterior envelopes
are enlarged outside the existing contact limits. Access, door openings,
stairs, terraces, utility clearances, plant roots, transport and pedestrian
routes, and the terrain are unchanged. The static conservative collision
remains authoritative, including roofs. In particular these changes do not
promise new rooftop access or introduce a place to walk.

This implementation intentionally changes architectural *details* rather than
rebuilding complete residential blocks or moving a whole floor. Larger
architectural transformations would require revalidating walking, transport,
utilities and site contacts with a new physical layout; the present system
does not claim those behaviours.

## Rendering and persistence

A separate dynamic, non-indexed mesh draws the small moving pieces with the
existing architecture materials. The normals, positions, texture coordinates
and finish indices are real attributes. The city mesh is never recreated
every frame. Construction is bounded to 320 modules and 48,000 vertices.
The renderer preallocates position and normal arrays once per layout and
updates their dirty contiguous span only when a quantized (1/1024) local
pose changes. At the actual maximum 2.52 m displacement this corresponds
to about 2.5 mm. There is one extra architecture batch and no per-frame heap
allocation. The shadow renderer uses the same mesh. The first photographic
sample requests current shadows. Later frames and exploration compare the
longest vertex travel in each module with the pose at the last atlas update.
Motion above one third of a shadow texel refreshes the projection, even with
a fixed sky.

`System::save` and `load` serialize elapsed local clocks in
`LONG_EXPOSURE_CHANGES 1` with the city seed, exact stable ID count and
each finite elapsed value. The loader bounds file size, rejects missing,
duplicate, unknown and incompatible identities and validates every record
before changing any local clock. The writer validates the sibling temporary
file before replacing it with a same-directory rename; it refuses to
overwrite an unknown, future or corrupt existing state. This is atomic
publication on the target Linux filesystem, not a claim of power-loss
durability on every operating system. User data belongs outside the source
and build tree. Reproducible comparison seeks can avoid changing the saved
ordinary exploration state.

## Validation

`transformation-test` is display-free and generates real city geometry
rather than a toy mesh. Verified on the pinned GCC C++26 build against seeds
42, 61 and 305:

| Seed | Modules | Moving triangles | Dormers | Louvers | Lattices | Canopies |
|---:|---:|---:|---:|---:|---:|---:|
| 42 | 179 | 8,274 | 123 | 40 | 9 | 7 |
| 61 | 226 | 11,242 | 143 | 57 | 17 | 9 |
| 305 | 183 | 8,978 | 115 | 46 | 13 | 9 |

**2,574 checks passed.** The checks cover stable identities, original
collision-volume correspondence, every vertex at both endpoints and
intermediate phases, no intersection with adjacent occupied building
volumes at the sampled extremes/midpoint, valid normals, four actual
geometry types, proximity time, independent phases, focus, bounded stalls,
same-seed rebuild and visibility continuity, exact save/reload and
protection of malformed/unknown state.

The optional [native graphics check](../tests/transformation_render.cpp)
uses the actual terrain scene and its dynamic renderer. In a software
OpenGL run at 1280×720 on llvmpipe, the matched camera over seed 42 dormer
270582939649 showed the revised tiled dormer emerging; 21,977 pixels
changed (16,758 in the central area). Both frames were generated by the
real renderer at the same camera and light; the explicit phase seek isolates
geometry for comparison. Sample capture export uses
`transformation-render-test build/validation/transformation/dormer`.
The frame comparison proves visible shape changes and genuine GL submission,
not a performance measurement on Vega 7 or a full artistic survey of every
seed. No generated screenshot belongs in the source history.
