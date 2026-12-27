#pragma once

#include "roads.hpp"

#include <optional>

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

std::optional<Stairway> fit_stairs(roads::Point bottom, roads::Point top, float width);
} // namespace streets
