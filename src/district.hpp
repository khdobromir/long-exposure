#pragma once

#include "exploration.hpp"

#include <vector>

namespace district {
struct Face {
    Vector3 a, b, c, d;
    Color color;
};

struct District {
    std::vector<BoundingBox> solids;
    std::vector<Face> faces;
};

District build();
} // namespace district
