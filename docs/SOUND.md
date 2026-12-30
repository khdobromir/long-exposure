# Listening to the city

Long Exposure has no background music. Wind, a channel's small waves, cables, foliage, concrete, the hum around a corner and transport that actually passes through the city carry the rhythm of photography. Wait long enough and the same place should sound different. Use contrast, not a continuous wall of noise.

## Field recording without borrowed recordings

The shipped 50 files are an original project sound bank generated offline. No external sound libraries, sampled locos, real-world field-recording copyright, speech, songs, sound-generation models or musical quotations are included. Each ambient layer is composed from circular noise filtering and acoustic event synthesis. Channel wave groups combine slow low-frequency swell and delayed fine foam. Falling rain adds randomized short contact resonances over a broad rain field. The narrower rain layer is lower and less dense, with irregular downspout drips. Leaves have intermittent small rustling bursts; summer and night insect layers use asynchronous shaped friction and chirps. A quiet alley contains low equipment airflow, faint knocks and isolated latches rather than a synthetic bustling crowd. Tram and ferry beds are constrained by their specific mechanical rhythms and moving source positions.

The result is a designed environmental sound field rather than a documentary sound recording. The same sound bank can adapt to future geography without commissioning fictional on-location recordings.

## Runtime

`src/soundscape.hpp` separates physical inputs and device ownership. The pure `weights`, `spatial`, `surface_at` and `StepClock` routines are independent of timing callbacks or a graphics context. `Soundscape` owns the optional pinned raylib audio device, 12 streaming voices, 38 small PCM effects and a lightweight peak-safety processor.

- The listener uses metres, observer yaw and actual walking displacement. Pan follows orientation, not screen coordinates. Observer footfalls are distance-triggered with stride varying by speed, never caused by input at a blocking wall or repositioning in flight. Wetness adds a quiet splash contact continuously rather than turning pavement instantly into puddles.
- Paved arterial road centres sound different from their footways. Pedestrian passages, stairs, quay and domestic approach paving use stone; raw ground and much soil behind setbacks use lighter crunch. Timber variants are authored for possible tagged decking, not applied indiscriminately to existing surfaces. The detailed city gets material categories from the same parcel land plan and network; standalone diagnostic terrain without a land plan uses a deliberately coarse ground category.
- The coast's surf weakens with distance from the quay, height and nearby buildings. Narrow lanes attenuate wind and distant transport. The shelter estimate visits all parcel bins within a nine-metre search radius. It uses distance to the nearest occupied footprints and their heights to estimate enclosure. Fence and retaining-wall identifiers belong to a separate index.
- The listener samples local unaccelerated weather. Rain fades to sheltered drops around architecture. Wetness and temperature affect step/insect sounds; daylight and phenology select realistic activity windows. Winter, snow, heavy rain and high flight altitude suppress summer insects. Positions with different weather get different mixtures without starting a new loop.
- Each actual visible-world transport actor submits a stable ID, kind, world position and measured speed. Only these sources activate vehicle loops. Distance, panning, speed-related pitch and gain use a soft falloff. Multiple vehicles of one kind sum acoustic energy with bounded volume and an energy-weighted bearing. Up to two nearest audible walking actors get independent displacement-based footfall clocks.
- Music-stream API is used only because it supplies looped compressed environmental media (no music). Beds and transport fade continuously over real fractions of a second and are paused below audibility. No frame path allocates a source list or new sound. The shared streaming scratch buffer in pinned raylib is primed once during construction. Footsteps/stale one-shots stop when unfocused, muted or relocated. A global bounded soft knee limits unusually dense coincident peaks without compressing ordinary quiet signals.
- Assets are located relative to the application, not the current working directory. Failure to open the audio device disables sound without affecting observation, weather or photographs; missing individual assets stay silent. A disabled backend is inert. All media and the audio callback are released before closing the owned device. Optional shutter opening/closing use actual photo transaction edges.

Settings use a linear 0–1 volume scalar and independent mute state. A muted player can still walk, discover, wait and expose a photograph; sound is atmosphere, not a required hidden signal.

## Reproduction and objective quality checks

No generators or codecs are required at runtime; CMake stages the actual Ogg/WAV assets beside the application. For offline regeneration from the repository root:

```sh
python3 tools/audio/render_soundscape.py
python3 tools/audio/verify_soundscape.py
```

Tested with Python 3.12.16, NumPy 2.3.5, SciPy 1.17.0, FFmpeg and ffprobe 7.1.6 with libvorbis. Synth recipes and articulation seeds are local; no network or private references. The Ogg serial, format and metadata are fixed. Render files are atomically replaced. The decoder-based check validates all 50 files, file hashes, exact format/duration, loop-boundary waveform relative to local adjacent-sample slopes, stereo/mono energy and 4× estimated intersample peaks. It also mixes an illustrative severe rain/tram/ferry/footstep scene, not a recording of someone playing. `tools/audio/verification.json` contains the results.

Pure CTest `soundscape` checks weather/season/spatial weights, presence gating, yaw pan, peak safety, step cadence and relocation, ground classes, and no-audio operation. `soundscape-test <path-to-audio-assets>` optionally exercises actual raylib startup/streaming, sound events, muting, focus, destruction and mix-callback sample peaks when a backend exists. An unavailable device is checked explicitly and reported rather than silently passing hardware playback. On the development worker this test passed both the ordinary missing-ALSA-device fallback and an isolated ALSA null playback configuration. The null sink delivered nonzero samples through the real raylib mix callback, loaded all 50 files and released the device; it is unpaced and not a latency or CPU benchmark. A realtime physical sink was unavailable (local PulseAudio IPC was blocked by the worker's sandbox). Real listening and the target laptop's device/CPU load remain separate validation points.

A useful manual route starts on the quiet residential hillside, goes down between houses, crosses the collector near a tram, then waits at the quay. Check wet-weather transitions, nighttime insects, a ferry moving out of earshot, repeated steps, panorama while turning, silent aerial flight, long exposure controls and the return to ground. Try mute/volume, focus loss and launching with audio disabled.
