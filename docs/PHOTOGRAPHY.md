# Photography

Enter the viewfinder with **F**. You can still move or fly, choose a viewpoint and change the camera field of view with the usual controls. A quiet thirds grid and corner marks are presented over the ordinary view; they do not become part of the photograph.

- **Up / Down:** shutter duration, from 1/1000 s to 8 s.
- **Left / Right:** ISO (relative sensitivity 50–800).
- **Space:** expose while composing. The observer remains at the exact starting pose while water, weather, the moving city and solar clock continue. Diagnostic geometry and transitions must be turned off.
- **Backspace:** cancel an exposure or leave its review for the viewfinder. **Space** in review also returns to the viewfinder. **F** leaves the camera completely.
- **Enter** in review: save the completed photograph once. The result is presented without compositional guides; it remains visible until returning to the viewfinder. The on-screen notebook records the location only after successful export.
- **U** outside camera mode: open or close the local photograph gallery. Left / Right browses the most recent saved photographs. The view uploads only the selected photograph, not the whole album.

## What the camera actually measures

Exploration allocates no photographic framebuffers. Entering the viewfinder prepares two shader programs. Opening the shutter allocates an RGBA16F scene with sampleable depth, one RGBA32F light integral with independent depth and an RGBA8 review at the drawable aspect up to 1920×1080. Compatible targets survive cancellation, review and recomposition. Each exposure clears the integral. The next opening after a resize replaces incompatible targets. Leaving the viewfinder releases all three. At 1080p the colour attachments total 55.4 MiB plus about 15.8 MiB for two four-byte depth surfaces before driver overhead.

The camera receives scene-linear light, including values above one, before the display curve and without the player interface. Each accepted frame adds `light × duration` by floating-point additive blending. The last interval ends exactly at shutter close. Stalls contribute at most 100 ms and paused frames carry no weight. Preview and review divide the accumulated light by recorded duration (automatic neutral density), multiply by ISO / 200 and apply the same highlight shoulder and gamma as ordinary viewing. This relative sensitivity makes long daylight exposures usable without another control. The artistic light scale has no absolute photometric calibration. Independent scene samples remain discrete.

## Moving subjects

The game and graphics fixture open the shutter before advancing the scene. The camera accepts the leading portion of each bounded simulation step. If the updated service clock reads `t`, the bounded step is `dt` and the shutter accepts `w`, the interval runs from `t - dt` to `t - dt + w`. Actors, local beams, wet highlights and directional shadows use the midpoint. For shutters up to 1/60 s this is the only pose per frame. Gameplay, weather and audio still advance once.

Longer shutters subdivide only visible moving trams. The renderer evaluates each actual trip at equal time midpoints, at least 240 times per second for opaque bodies and windows and four times as often for head and tail lamps. Stops keep the ordinary sharp mesh. The two track positions determine near-to-far order. Projecting each cab against the opaque world depth and the nearer vehicle's body depth permits partial trails behind foreground objects and at screen edges.

The scene remains available while car meshes draw into the integral. A depth pass selects the closest vehicle surface for each body interval. Its colour replaces the background by adding `(car − scene) × interval`. At lens pixels only the background is subtracted. Lenses add emission separately with one quarter of that interval per sample. Finally the camera adds `scene × w` once. The city is drawn once per frame without image history or per-sample readback.

Sampling remains finite. Very close passes can reveal residual contours. Reflected light, contact patches and shadows have coarser timing than the lamps. Wires and rain blend later without opaque depth, so their coverage across a moving silhouette is approximate.

## Review and export

The closing frame produces an RGBA8 review image. Pressing Enter reads back that texture on the GL thread. The camera retains the pixels until a single background export completes. The worker uses a private instance of the PNG encoder bundled with raylib, reads the rows in reverse order and writes the PNG and JSON together in a reserved temporary directory. It uses no raylib or OpenGL calls. The target filesystem must support hard links. Linking the sidecar first and the PNG last makes complete pairs visible to the gallery without replacing existing names. A failed export removes its temporary outputs and can be retried while the review remains open.

While saving you can recompose, leave the camera, open the gallery or change seed. The next export waits for a new Enter press after the current one finishes. Only successful publication updates the originating journal. Normal shutdown waits for any pending export.

The photo directory is `photographs/` under the application's normal data directory (`$XDG_DATA_HOME/long-exposure` or `~/.local/share/long-exposure` on Linux, `%LOCALAPPDATA%/Long Exposure` on Windows). Each JSON file records the scene seed, start camera position/yaw/pitch/FOV, shutter, actual integrated seconds, number of frames, ISO/gain, dimensions, weather time, season, civil hour, whether dynamic lighting was enabled and local precipitation/cloud/wetness/fog at shutter opening. The existing display and simulation controls stay independent of these saved metadata.

## Tests

`photo-exposure-test` is display-free: all shutter choices across 24, 30, 60, 120, 144 and 240 Hz, exact end weights, nonfinite/paused intervals, long stalls, and relative sensitivity. `tests/photo_render_tests.cpp` additionally exercises the actual float framebuffers and exported PNG using a fifteen-frame moving light, asymmetric static colors and a deliberately bright UI layer. Its pixel checks reject images made from only the last frame, incorrectly gamma-space averaged light, vertical inversion, fabricated traces between samples, and inclusion of the UI. Float readback tests check unequal and clipped HDR samples, cancellation, target reuse, a constant eight-second exposure and a bright transient among 479 dim samples. A tram fixture checks light and window coverage at 30 and 60 Hz, a stationary lens and a solid foreground pole. A second export verifies unequal frame weights and ISO gain against the actual exported pixels. Rendering tests require a real supported OpenGL context. Configure with `-DLE_GRAPHICS_TESTS=ON`, build `photo-render-test`, and run `ctest --test-dir build/debug -R photo-render --output-on-failure` (or the matching release path). The fixture creates its uniquely named PNG/JSON pairs under the build validation directory.
