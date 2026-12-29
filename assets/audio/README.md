# Environmental audio assets

This original sound bank was produced specifically for Long Exposure, using digital filtered-noise, physical resonant-mode and transient-envelope synthesis. No library samples, recordings, voices, songs, external audio-generation models or protected music were used. There is deliberately **no score**: the city itself is the subject of listening.

The source recipes are in `tools/audio/render_soundscape.py`; the files here are the runnable inputs. They are project-authored material, not third-party sound effects. This note does not designate a separate license for the game or its assets.

- `bed/`: 12 independently phased, loopable 32 kHz stereo Ogg Vorbis beds (air, channel, pavement rain, sheltered rain, leaves, alley, daytime cicadas, nocturnal insects, tram, ferry, rail/train and road vehicle).
- `events/`: 38 original mono PCM WAV one-shots, six variations each of asphalt/stone/soil/timber/wet footsteps and pedestrian footfalls, plus two mechanical shutter movements.

Only voices supported by the actual scene are played. Train and road-vehicle beds are available if those actor types exist; the soundtrack does not invent an unseen vehicle to make a street feel busier.
