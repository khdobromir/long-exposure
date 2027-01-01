#pragma once

#include <raylib.h>
#include <array>
#include <algorithm>

// The world advances first. Only the leading weight seconds belong to this exposure.
struct ExposureFrame {
    float step{}, weight{};
    unsigned integral{};
    Texture2D color{}, depth{};

    [[nodiscard]] double time(double now, double fraction) const {
        return std::max(0., now-step) + fraction*weight;
    }
};

// All directions point from a surface towards its light source (Y up).
// Sunlight/ambient are linear irradiance factors; sky and fog are display RGB
// in [0,1] because they describe the colour of the visible atmosphere directly.
struct Lighting {
    Vector3 sun_direction{-0.7392f, 0.6107f, -0.2837f};
    Vector3 sunlight{1.50f, 1.16f, 0.78f};
    Vector3 ambient{0.25f, 0.34f, 0.49f};
    Vector3 sky_zenith{0.11f, 0.43f, 0.77f};
    Vector3 sky_horizon{0.77f, 0.85f, 0.88f};
    Vector3 fog_color{0.49f, 0.65f, 0.80f};
    Vector3 foliage_tint{1.0f, 1.0f, 1.0f}; // scene-linear seasonal multiplier
    float blossom{.75f}; // bloom coverage for the existing flowering species
    float snow{}; // 0..1 surface cover on upward ground/roof
    float fog_density{0.00065f}; // metres^-1; local scenes use a bounded distance correction
    float cloud_cover{0.22f}; // 0..1
    float cloud_seconds{}; // smooth bounded visual cloud time
    float wetness{}; // 0 dry, 1 fully wet road and roof
    float wind{0.38f}; // normalised gust sea ripples / cloud motion
    float exposure{1.0f}; // positive scene-linear exposure multiplier on illuminated surfaces
    const ExposureFrame* photo{}; // photographic scene target, before the display curve
    bool cast_shadows{true}; // optional low-load mode; all materials/ambient/weather remain
};

struct TramLights {
    Vector3 center, left, right;
};

// Borrowed for a draw. Empty handles select uniform weather or unshadowed light.
struct LightingMaps {
    Texture2D weather{}, shadow{};
    Matrix transform{};
    bool shopfronts{};
    std::array<TramLights, 2> trams{};
    Texture2D grid{}, grain{};
    std::size_t tram_count{};
};

struct Illumination {
    Shader shader{};
    std::array<int, 7> colors{};
    int weather{-1}, fog{-1}, time{-1}, exposure{-1}, blossom{-1}, region{-1},
        linear_output{-1}, shadow_enabled{-1}, shadow_transform{-1};
    int shopfronts{-1}, trams{-1}, tram_count{-1};
    void bind(Shader source);
    void apply(const Lighting& light, const LightingMaps& maps) const;
};
