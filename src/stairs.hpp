#pragma once

#include <raylib.h>

#include <optional>
#include <algorithm>
#include <cmath>

namespace streets {
// Distances along the uphill axis, measured from the first riser.
struct Stairway {
    Vector2 start, axis;
    float low, high, tread, width;
    int steps, flights;
    static constexpr float landing = 1.35f, pad = 1.5f;

    int first(int flight) const { return steps * flight / flights; }
    float level(int step) const;
    float begin(int flight) const;
    float end(int flight) const;
    float run() const { return end(flights - 1); }
    float height(float s) const;
    Vector2 at(float s, float lateral = 0) const;
};

// Include the cells used to feather ground contact beyond the edge of the deck.
void foundation(const Stairway& s, const auto& grid, auto visit) {
    const auto end = s.at(s.run());
    const int left = std::max(0, static_cast<int>(grid.half_x() + std::min(s.start.x, end.x) - 6));
    const int top = std::max(0, static_cast<int>(grid.half_z() + std::min(s.start.y, end.y) - 6));
    for (int j = top; j <= grid.nz && static_cast<float>(j) <= grid.half_z() + std::max(s.start.y, end.y) + 6;
         ++j)
        for (int k = left;
             k <= grid.nx && static_cast<float>(k) <= grid.half_x() + std::max(s.start.x, end.x) + 6; ++k) {
            const Vector2 v{static_cast<float>(k) - grid.half_x() - s.start.x,
                            static_cast<float>(j) - grid.half_z() - s.start.y};
            const float along = v.x * s.axis.x + v.y * s.axis.y;
            const float side = std::abs(v.x * s.axis.y - v.y * s.axis.x) - 0.5f * s.width;
            const float outside = std::max({-along - s.pad, along - s.run() - s.pad, side});
            if (outside > 2.2f) continue;
            if (outside > 1.42f) {
                visit(k, j, std::nullopt);
                continue;
            }
            // A convex transition can lift a triangle by at most slope * diagonal / 4.
            float bed = s.height(along) - 0.025f;
            for (int f = 0; f < s.flights; ++f)
                if (std::abs(along - s.begin(f)) <= 1.42f) {
                    const float u = (along - s.begin(f)) / 1.42f;
                    bed -= 0.48f * (1 - u * u) * (s.level(1) - s.low) / s.tread;
                    break;
                }
            visit(k, j, bed);
        }
}
} // namespace streets
