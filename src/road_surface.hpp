#pragma once

#include "roads.hpp"

namespace roads {
// Signed distance inside each street class, plus local coordinates for flush paint.
struct Pavement {
    std::array<float, 6> inset{-100, -100, -100, -100, -100, -100};
    float grade{}, lateral{}, station{}, marking{}, change{}, path_offset{};
};

struct Surface {
    terrain::Field field;
    std::vector<Pavement> pavement;
    int invalid_grades{};
};

struct RoadMesh {
    terrain::Section surface;
    std::vector<unsigned char> minor;         // local insets and signed footway offset
    std::vector<float> bands, paint, grading; // vec4, vec2, vec2
};

Surface integrate(const terrain::Field& original, const Graph& graph,
                  const terrain::Landscape& land = terrain::coast, const Settings& settings = {},
                  std::span<const streets::Stairway> stairs = {});
// Transfer whole triangles (including shoulders) from terrain batches, preserving contact exactly.
std::vector<RoadMesh> extract_roads(const Surface& surface, std::span<terrain::Section> sections);
} // namespace roads
