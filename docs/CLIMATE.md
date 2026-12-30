# Daylight and moving weather

The city uses the geographic orientation defined in [TERRAIN](TERRAIN.md): east
is −X, north is +Z, up is +Y. The lighting reference is the latitude and
longitude of a site near Onomichi (34.41° N, 133.20° E). A fictional city's
microclimate need not reproduce an observation station or real weather forecast.

## Three independent controls

`climate::System` stores a civil hour (Japanese Standard Time, UTC+9), a selected
seasonal date in a repeating 365-day year, and elapsed weather time in seconds.
The seed determines the weather field, not the sun's position. All calculations
use local metres and are display-free.

- A normal day runs at two virtual minutes per real simulation second. Daylight
  wraps daily on the selected seasonal date. A higher day rate or a direct hour
  change affects the sun, not the clouds, wind, precipitation, or their motion.
- Seasonal date 0 means 1 January. Advancing or choosing the seasonal date
  changes both the solar path and smoothly weighted seasonal tendencies.
  Deliberately keep this control independent of the rapidly repeating day;
  do not advance a year of weather by scrubbing a photographed sunset.
- Weather advances at one second per simulation second. Like other local scene
  updates, a stall advances at most 100 ms and lost focus pauses it. Weather
  is not accelerated by the civil clock. Explicit `--weather-seconds` permits
  a deterministic matched visual comparison. At equal seed, seasonal date,
  positions and weather time, the weather field is the same.

For local comparison, use `--hour 8`, `--hour 16`, and `--hour 23` with
`--day-rate 0` and the same seed, day and weather time. Values passed with
`--day` are zero-based days of the ordinary year. Day 94 shows the spring
blossom tendency, 171 the rain-season climate, 190 warm foliage and 309
autumn colour. These are artistic envelopes, not dates of guaranteed Japanese
blossoming or observed weather.

## Sun and colour

The compact [NOAA solar-position equations](https://www.gml.noaa.gov/grad/solcalc/solareqns.PDF)
provide solar declination and the equation of time as annual Fourier series.
For the selected date, evaluate them at its noon so repeated civil-hour cycles
have no discontinuity at midnight. Apply the longitude correction relative to
the JST meridian (135° E), then compute the geometric altitude and the
east/up/north direction from the solar hour angle and latitude. Geographic
east is negated for the game coordinate system. The unit vector points *toward*
the sun, including below the horizon. This model has no atmospheric refraction,
topography-dependent horizon calculation or leap years; it is a geographically
meaningful illumination approximation.

At the project latitude a numerical minute sweep gives approximately 14.30
geometric daylight hours at the June solstice and 9.68 in December. The rising
sun comes from the geographical northeast in summer and southeast in winter,
not fixed along the district's painted road. Direct light fades out near the
horizon. Low sun is amber; higher sun is less warm. Diffuse twilight and blue
night ambient are separately controlled, so they do not depend on a sun
direction under the horizon.

`climate::lighting` maps a sample to the shared material contract:
sunlight and ambient are scene-linear relative irradiance, visible sky and fog
are display RGB, and the haze coefficient is inverse metres. Weather attenuates
direct irradiance and modifies diffuse and sky colour. The regional shader
samples and particle renderer may use other positions in the same field;
there is no contradiction between rain over the channel and a sunlit lookout.

## Regional field

A weather query is stateless and allocates no storage. A fixed unsigned integer
hash yields reproducible values at lattice corners; cubic smoothstep
interpolates between lattice points in X/Z and between slowly evolving time
slices. Signed lattice coordinates convert modulo 2³². Three bands combine
720 m maritime systems, 205 m neighbourhood fronts and 86 m broken cloud
detail. The two broadest bands evolve over 900 and 660 seconds. A seeded wind
heading advances the field at approximately 0.5–1 m/s real time, while the
returned gust vector gives local wind in m/s. These are deliberately compressed
spatial and temporal scales for a 400 m detailed district.

Cloud cover and humidity derive from one continuous moisture field. Rain
requires both moist air and cloud cover; overcast does not imply rain.
The rain-season tendency increases humidity modestly without forcing every
district to rain. A periodic seasonal temperature with regional departures
splits a single precipitation intensity into rain and snow. Winter permits
occasional local snow; routine midsummer snow is not simulated. Sea-side fog
and precipitation haze are smoothly weighted. Recent precipitation sampled at
48 and 126 seconds in the same field leaves trailing wet patches and settled
snow. Surface condition does not depend on whether the observer was there to
render it. Rebuilding geometry is unnecessary.

For reproducible demonstration, compare seed 42, day 94, weather second 850.
Sampling the actual −200..200 m district on a 10 m grid produces 245 points
with cloud cover below 0.25 and 184 points with rain intensity above 0.5 out of
1,681 at the same instant. Weather second 3350 offers another divided field.
These counts verify spatial coexistence in the model, not the artistic
quality or visibility of every shower. The [regional texture](LIGHTING.md) interpolates four weather channels at 25 m spacing. Sound and precipitation sample the continuous field directly.

`Season` also provides blossom, green, autumn, cold-season potential,
foliage tint and density. These are inputs to representation. Root positions,
terrain, routes, vegetation identity and collision are untouched by this
module. A colour change alone is not a full blossom/senescence geometry model.

## Checks and boundaries

The CMake test target for [tests/climate.cpp](../tests/climate.cpp) should run
with the ordinary display-free CTest suite. It checks geometric solstitial
day lengths and direction, continuous daily/yearly wrap, clock independence,
focus and stall handling, finite extreme input, exact same-seed samples,
smooth boundaries in space and time, spatially simultaneous dry/rain areas,
seasonal snow, retained wetness, and the lighting uniform contract. The tests
also check that bounded values and normalized directions remain valid over a
solar/calendar sweep.

Verified standalone with GCC 14.2, C++26 and the project's pinned raylib
headers: 52 checks, zero failures. This establishes CPU behavior only.
Rendering on the target Vega 7 and visual quality of the actual scene require
the integrated graphics tests and matched captures. No fluid dynamics,
weather forecast accuracy, planet-scale atmosphere or target-hardware
performance is claimed.
