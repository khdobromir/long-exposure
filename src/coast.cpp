#include "terrain.hpp"

namespace terrain {
namespace {
// West ridge, east spur, winding saddle and a lower shoulder above the plain.
// Each row gives four X handles, start/peak/end Z, half-width and signed relief.
constexpr Curve curves[]{
    {{-168, -38, -78, -180}, -132, 158, 345, 145, 26},
    {{165, 175, 48, 122}, -156, 64, 245, 114, 21},
    {{-44, 120, -100, 55}, -106, 111, 308, 78, -9},
    {{-210, -205, -118, -160}, -146, -24, 117, 95, 9},
};
constexpr Terrace terraces[]{
    {{-95, 140}, 12, 42, 51},
};
} // namespace

const Landscape coast{2, -144, 166, 24, curves, terraces};
} // namespace terrain
