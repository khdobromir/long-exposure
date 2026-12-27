#include "stairs.hpp"

#include <raymath.h>

#include <cmath>

namespace streets {
float Stairway::level(int step) const {
    return std::lerp(low, high, static_cast<float>(step) / static_cast<float>(steps));
}

float Stairway::begin(int flight) const {
    return static_cast<float>(first(flight)) * tread + static_cast<float>(flight) * landing;
}

float Stairway::end(int flight) const {
    return static_cast<float>(first(flight + 1)) * tread + static_cast<float>(flight) * landing;
}

float Stairway::height(float s) const {
    for (int f = 0; f < flights; ++f) {
        if (s <= begin(f)) return level(first(f));
        if (s < end(f))
            return std::lerp(level(first(f)), level(first(f + 1)), (s - begin(f)) / (end(f) - begin(f)));
    }
    return high;
}

Vector2 Stairway::at(float s, float lateral) const {
    return start + axis * s + Vector2{-axis.y, axis.x} * lateral;
}

std::optional<Stairway> fit_stairs(roads::Point bottom, roads::Point top, float width) {
    const float rise = top.height - bottom.height, run = Vector2Distance(bottom.xz, top.xz);
    if (!(rise > 0 && run > 0 && width >= 1.2f && width <= 3)) return {};
    std::optional<Stairway> best;
    float score = roads::blocked;
    for (int n = 6; n <= 180; ++n) {
        const float count = static_cast<float>(n), riser = rise / count;
        if (riser < 0.13f || riser > 0.19f) continue;
        const int flights = (n + 14) / 15;
        const float tread = (run - Stairway::landing * static_cast<float>(flights - 1)) / count;
        if (tread < 0.25f || tread > 0.4f) continue;
        const float error = std::abs(riser - 0.16f) + 0.25f * std::abs(tread - 0.33f);
        if (error >= score) continue;
        score = error;
        best = Stairway{bottom.xz, (top.xz - bottom.xz) / run, bottom.height, top.height, tread, width, n,
                        flights};
    }
    return best;
}
} // namespace streets
