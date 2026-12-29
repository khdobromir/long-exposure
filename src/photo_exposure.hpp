#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace photography {
// Temporal exposure in unaccelerated simulation seconds. The final image uses
// the integral divided by the recorded time (automatic neutral-density
// compensation), then relative sensitivity; capture does not speed up the city.
inline constexpr std::array<double, 9> shutter_values{1. / 1000., 1. / 250., 1. / 60.,
                                                    1. / 15., .25, 1., 2., 4., 8.};
inline constexpr std::array<const char*, 9> shutter_labels{"1/1000", "1/250", "1/60", "1/15", "1/4",
                                                           "1 s", "2 s", "4 s", "8 s"};
inline constexpr std::array<int, 5> iso_values{50, 100, 200, 400, 800};
constexpr int default_shutter = 2, default_iso = 2;

struct Exposure {
    double shutter{shutter_values[default_shutter]};
    double elapsed{};
    unsigned samples{};

    void reset(double requested) noexcept {
        shutter = std::clamp(std::isfinite(requested) ? requested : 1. / 60.,
                             shutter_values.front(), shutter_values.back());
        elapsed = 0.;
        samples = 0u;
    }

    // World and camera clocks discard unusually long stalled intervals. A
    // one-frame shutter takes one sample even on a slow rendering machine.
    [[nodiscard]] float sample(float real_seconds) noexcept {
        if (complete() || !std::isfinite(real_seconds) || real_seconds <= 0.f) return 0.f;
        const double weight = std::min({static_cast<double>(real_seconds), .1, shutter - elapsed});
        elapsed += weight;
        ++samples;
        return static_cast<float>(weight);
    }
    [[nodiscard]] bool complete() const noexcept { return elapsed >= shutter; }
    [[nodiscard]] float progress() const noexcept { return static_cast<float>(elapsed / shutter); }
};

inline constexpr float sensitivity(int iso) noexcept {
    return static_cast<float>(iso) / static_cast<float>(iso_values[default_iso]);
}
} // namespace photography
