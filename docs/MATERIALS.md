# Surface authoring

The game uses the checked-in PNGs in `assets/materials/`. Building, installing and playing need no editor, GPU compute support or export scripts.

## Rebuild on Linux

Use the complete [Material Maker 1.8 Linux release](https://github.com/RodZill4/material-maker/releases/tag/1.8) with its adjacent node library. The SHA-256 of `material_maker_1_8_linux.tar.gz` is `8e8eb7050e75086cfafeb4ddc0b09c4fe117f529693e611d6fccca1651e913b3`. The binary includes Godot. Use a graphical session with Vulkan compute, Python 3, GNU stdbuf and ImageMagick 7. X11 through XWayland works.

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

All five graphs are original and use stock procedural nodes from the [1.8 library](https://github.com/RodZill4/material-maker/tree/1.8/addons/material_maker/nodes). They reference node names and parameters. There are no imported images, example materials, community graphs, environments, fonts or embedded shader sources. The [MIT license](https://github.com/RodZill4/material-maker/blob/1.8/LICENSE.md) covers the editor and its project code. Only pixels computed from the graphs ship. No editor, engine, library, export template or third-party artwork is included. Check the rights of any new inputs independently.
