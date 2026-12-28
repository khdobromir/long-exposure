#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include <raylib.h>

namespace coast {
constexpr float sea = 0, deck = 2, flight_limit = -495, ceiling = 380;
constexpr float coping = .32f;

// X increases towards geographical west. A narrow basin cuts into the quay
// between two projecting berths. Knots also define the ends of the wall panels.
constexpr Vector2 edge[]{{-400, -216}, {-285, -226}, {-240, -226}, {-225, -252}, {-195, -252}, {-175, -224},
                         {-118, -224}, {-74, -216},  {-27, -216},  {-6, -221},   {52, -221},   {68, -245},
                         {82, -245},   {105, -211},  {147, -211},  {165, -238},  {192, -238},  {210, -224},
                         {300, -224},  {370, -215},  {400, -215}};

inline float quay(float x) {
    auto b =
        std::lower_bound(std::begin(edge), std::end(edge), x, [](Vector2 p, float v) { return p.x < v; });
    if (b == std::begin(edge)) return b->y;
    const auto a = b[-1];
    if (b == std::end(edge)) return a.y;
    return std::lerp(a.y, b->y, (x - a.x) / (b->x - a.x));
}

// Support the entire disc even at the concave corners of the basin.
inline float walking_limit(float x, float radius) {
    float z = std::max(quay(x - radius), quay(x + radius));
    for (auto p : edge)
        if (std::abs(x - p.x) < radius) z = std::max(z, p.y);
    return z + coping + radius;
}
} // namespace coast
