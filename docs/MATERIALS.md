# Surface authoring

The game uses the checked-in PNGs in `assets/materials/`. Building, installing and playing need no editor, GPU compute support or export scripts.

## Rebuild on Linux

Use the complete [Material Maker 1.8 Linux release](https://github.com/RodZill4/material-maker/releases/tag/1.8) with its adjacent node library. The SHA-256 of `material_maker_1_8_linux.tar.gz` is `8e8eb7050e75086cfafeb4ddc0b09c4fe117f529693e611d6fccca1651e913b3`. The binary includes Godot 4.7.2. Use a graphical session with Vulkan compute, Python 3, GNU stdbuf and ImageMagick 7. X11 through XWayland works.

```sh
export MATERIAL_MAKER=/path/to/material_maker_1_8_linux/material_maker.x86_64
python3 tools/materials/export.py build/material-check
diff -rq assets/materials build/material-check
# To publish intentional edits into the working tree
python3 tools/materials/export.py
```

Open an [original graph](../art/materials) in the editor. Follow the named layers from left to right. Keep the procedural seeds locked and frequencies periodic. Change the pigment mix, the height source of Relief or the roughness input, then save the graph. Use the same size exponent on Relief and Material. Keep editor paths, caches and previews out of commits.

The [batch exporter](https://rodzill4.github.io/material-maker/doc/command_line.html) uses `--target "Godot/Godot 4 Standard" --size 0` for the graph sizes. It writes intermediate albedo, normal and ORM images and a disposable resource file. On Linux the 1.8 process can remain alive after printing Done. The script waits for all success messages, allows two seconds for shutdown and terminates only its own lingering editor. Incomplete runs and malformed channels fail before publishing. Compare results on the same driver first. GPU arithmetic and PNG encoding can vary across machines.

## Provenance

All five graphs are original and use stock procedural nodes from the [1.8 library](https://github.com/RodZill4/material-maker/tree/1.8/addons/material_maker/nodes). They reference node names and parameters. There are no imported images, example materials, community graphs, environments, fonts or embedded shader sources. The [MIT license](https://github.com/RodZill4/material-maker/blob/1.8/LICENSE.md) covers the editor and its project code. The stock [FBM node](https://github.com/RodZill4/material-maker/blob/1.8/addons/material_maker/nodes/fbm4.mmg) also identifies MIT noise functions by Inigo Quilez. The game ships the computed pixels. It includes no editor code, Godot components, export templates or third-party textures from this workflow. Check the rights of any new inputs independently.

## Runtime contract

One repeating RGBA8 UNORM PNG per family. R is a grayscale pigment control around an authored midpoint (0.44 for mineral surfaces, about 0.5 elsewhere). G and B store the exported tangent normal X and Y. Decode the perturbation as `(gb - 0.5) * vec2(2, -2)`. PNG rows run in increasing texture V, while the export's green points up the image. Scale the two components for the finish, add along the surface axes and normalize. A holds the G channel of ORM, a roughness mask around 0.5. Alpha never sets opacity. Larger values generally spread the highlight. Coatings and glaze remain dielectric. Bright steel rails have a separate analytic response. There is no metallic, displacement or occlusion texture for these finishes.

| Tile | Repeat in metres | Texels/m | Placement |
| --- | --- | --- | --- |
| Asphalt, 1024² | 3.2 × 3.2 | 320 | World XZ across the district. Reuse A at 31 m for patch and retention variation. |
| Concrete, 512² | 2.2 × 2.2 | 233 | XZ on decks, across the face and up on walls and risers. |
| Ceramic, 512² | 1.7 × 1.7 | 301 | Along the eave and up the slope. Existing 292 × 255 mm courses determine the rolls and lips. |
| Timber, 512² | 2.6 × 1.18 | 197 × 434 | Along horizontal boards and across their width. A stable offset per board uses the continuous UV derivatives. |
| Paint, 512² | 2.4 × 2.4 | 213 | Across the face and up shutters, siding, condenser panels and standing seam roofs. |

These are projected distances. A steep tread edge switches planes. Walls and roof faces use their own orientation at corners. Level caps have a stable fallback axis. World projection keeps road joins aligned and can slightly compress the pattern on grades. The slope of a roof and the angle of a shopfront come from the mesh. The existing road tangent and UV streams retain their grading and paint data.

All channels are numerical. Raylib loads straight bytes and generates a full mip chain with trilinear filtering. The shaders modulate the existing encoded palette and call `linearRGB` once before [lighting](LIGHTING.md). The maps contain no baked sun, lamps, shadows or exposure. [Photography](PHOTOGRAPHY.md) receives scene-linear light before the display curve.

The regional wetness sample controls absorption and sheen. Roughness, wear and the slower asphalt pattern vary local retention. On nearly horizontal surfaces, a film softens fine normals as the surface saturates. Paired lens highlights still use the moving lamps and view direction. This approximates water in low spots without tracking depth or flow. Course joints, gutters, paint and rail placement remain procedural.

To add a finish, choose an existing projection and tile where possible. For a new family, add a graph and size to [the exporter](../tools/materials/export.py), stage the PNG in CMake, and bind a free 2D slot on the appropriate scene material. Check the [graphics cases](GRAPHICS_DIAGNOSTICS.md) at street level and from above. Compare a saved photograph with the still under matching light.
