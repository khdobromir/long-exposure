#pragma once

#include "lighting.hpp"

#include <array>
#include <cstdint>
#include <raylib.h>

namespace climate {

// A repeating ordinary year; day 0 is 1 January. Coordinates agree with the
// district: geographic east = -X, north = +Z, up = +Y.
inline constexpr double year_days = 365.0;
inline constexpr double latitude = 34.41;
inline constexpr double longitude = 133.20; // degrees east
inline constexpr double default_hour = 16.0;
inline constexpr double default_season_day = 104.0;
inline constexpr double default_day_rate = 2.0; // virtual minutes per real second
inline constexpr double max_weather_seconds = 31536000.0;

struct Solar {
    Vector3 direction{}; // unit vector *toward* the sun, even below the horizon
    Vector3 color{}; // linear relative direct irradiance, before daylight/cloud attenuation
    Vector3 sky_zenith{}, sky_horizon{}; // display RGB, unoccluded sky
    float elevation{}; // geometric elevation, radians
    float daylight{}, twilight{}; // direct intensity, and diffuse sky/twilight fraction
    float hour{}; // civil JST (UTC+9), independent of longitude correction
};

struct Season {
    float day{}; // selected position in the ordinary year, [0,365)
    float blossom{}, green{}, autumn{}, snow{}; // smoothly weighted phenology / cold-season potential
    float foliage_density{1.0f};
    Vector3 foliage_tint{1.0f,1.0f,1.0f}; // scene-linear multiplier; no geometry changes
};

struct Weather {
    // All scalar coverage/intensities are [0,1]. Rain and snow partition the
    // same local precipitation, rather than inventing independent storms.
    float cloud{}, rain{}, snow{}, fog{}, wetness{}, humidity{}, snow_cover{};
    float temperature{}; // illustrative local air temperature, Celsius
    Vector2 wind{}; // local X,Z m/s, not a compass heading
};

struct Sample {
    Solar solar{};
    Weather weather{};
    Season season{};
};

// No GPU, allocation, frame history, global RNG or system-clock dependency.
// A sample is a pure function of seed, local position and the two clocks.
class System {
public:
    explicit System(std::uint32_t seed = 42) noexcept : seed_(seed) {}

    void update(float seconds, bool focused) noexcept;
    void set_seed(std::uint32_t seed) noexcept { seed_ = seed; }
    void set_hour(double jst_hours) noexcept;
    void set_season_day(double day) noexcept;
    void set_day_rate(double virtual_minutes_per_second) noexcept;
    void set_weather_seconds(double elapsed) noexcept;

    [[nodiscard]] std::uint32_t seed() const noexcept { return seed_; }
    [[nodiscard]] double hour() const noexcept { return hour_; }
    [[nodiscard]] double season_day() const noexcept { return season_day_; }
    [[nodiscard]] double day_rate() const noexcept { return day_rate_; }
    [[nodiscard]] double weather_seconds() const noexcept { return weather_seconds_; }

    [[nodiscard]] Solar sample_solar() const noexcept;
    [[nodiscard]] Season sample_season() const noexcept;
    [[nodiscard]] Weather sample_weather(Vector2 district_xz) const noexcept;
    [[nodiscard]] Sample sample(Vector2 district_xz) const noexcept;

private:
    std::uint32_t seed_;
    double hour_{default_hour};
    double season_day_{default_season_day};
    double day_rate_{default_day_rate};
    double weather_seconds_{};
};

// RGBA8 texel centres span the district and flight corridor, including both endpoints.
struct WeatherGrid {
    static constexpr int side = 41;
    std::array<Color, side * side> cells{};
    bool update(const System& system);

private:
    double seconds_{-1}, season_{-1};
    std::uint32_t seed_{};
};

// Convert the same physical/weather sample into the shared material contract.
// Sky/fog colours are display RGB; sunlight and ambient are linear factors.
[[nodiscard]] Lighting lighting(const Sample& values, double weather_seconds) noexcept;

} // namespace climate
