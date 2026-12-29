#pragma once

#include <raylib.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace weather {
// A world-aligned lattice of repeating fall paths; never follows the observer.
// A drop is identified by its signed cell and slot, not by iteration order.
constexpr float column_size = 7.f, layer_size = 5.f;
constexpr float particle_range = 30.f;
constexpr unsigned slots_per_cell = 18;

struct Particle {
    Vector3 position{}, velocity{};
    float rank{}, variation{}, life{};
};

inline constexpr std::uint32_t mix(std::uint32_t v) noexcept {
    v = (v ^ (v >> 16)) * 0x7feb352du;
    v = (v ^ (v >> 15)) * 0x846ca68bu;
    return v ^ (v >> 16);
}

inline constexpr float random(std::uint32_t key, std::uint32_t channel) noexcept {
    return static_cast<float>(mix(key + channel * 0x9e3779b9u) >> 8) * (1.f / 16777216.f);
}

inline constexpr float smooth(float low, float high, float value) noexcept {
    const float t = std::clamp((value - low) / (high - low), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

// A soft intensity threshold prevents random drops popping at weather boundaries.
inline constexpr float coverage(float intensity, float rank) noexcept {
    return smooth(0.f, .14f, intensity) * smooth(rank - .055f, rank + .055f, intensity);
}

inline Particle particle(int x, int y, int z, unsigned slot, double seconds, Vector2 wind,
                         bool snow, std::uint32_t seed = 0) noexcept {
    const auto key = mix(seed ^ mix(static_cast<std::uint32_t>(x) * 0x52dce729u) ^
                         mix(static_cast<std::uint32_t>(y) * 0x38495ab5u) ^
                         mix(static_cast<std::uint32_t>(z) * 0x94d049bbu) ^ mix(slot) ^
                         (snow ? 0x85ebca6bu : 0u));
    const float size = random(key, 1u);
    const float fall = snow ? std::lerp(.82f, 1.65f, size) : std::lerp(6.7f, 10.1f, size);
    // Use double for the phase so a long walk doesn't quantise the motion.
    const double time = std::isfinite(seconds) ? std::clamp(seconds, -1.e9, 1.e9) : 0.;
    const double cycle = time * static_cast<double>(fall) / layer_size + random(key, 2u);
    const float phase = static_cast<float>(cycle - std::floor(cycle));
    // Drifting paths remain close to their hashed column. Smoothly changing
    // wind modulates the lean ahead of a drop, including during a transition.
    const auto drift = [&](float w) {
        return std::isfinite(w) ? std::clamp(w, snow ? -1.6f : -4.5f, snow ? 1.6f : 4.5f) : 0.f;
    };
    const float wx = drift(wind.x), wz = drift(wind.y);
    const float travel = (phase - .5f) * layer_size / fall;
    float dx = wx * travel, dz = wz * travel;
    float vx = wx, vz = wz;
    if (snow) {
        constexpr double pi2 = 6.283185307179586;
        const auto angle = static_cast<float>(pi2 * (phase + random(key, 3u)));
        dx += .16f * std::sin(angle);
        dz += .16f * std::cos(angle);
        const float angular_speed = static_cast<float>(pi2) * fall / layer_size;
        vx += .16f * angular_speed * std::cos(angle);
        vz -= .16f * angular_speed * std::sin(angle);
    }
    return {{(static_cast<float>(x) + random(key, 4u)) * column_size + dx,
             (static_cast<float>(y) + 1.f - phase) * layer_size,
             (static_cast<float>(z) + random(key, 5u)) * column_size + dz},
            {vx, -fall, vz}, random(key, 6u), size,
            smooth(0.f, .08f, phase) * (1.f - smooth(.92f, 1.f, phase))};
}
} // namespace weather
