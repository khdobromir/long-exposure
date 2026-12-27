#include "terrain.hpp"

#include <algorithm>

namespace terrain {
namespace {
Vector3 vertex_normal(const Field& field, int i, int j) {
    const auto grid = field.grid();
    const int left = std::max(0, i - 1), right = std::min(grid.nx, i + 1);
    const int north = std::max(0, j - 1), south = std::min(grid.nz, j + 1);
    const float dx =
        (field.vertex(right, j) - field.vertex(left, j)) / (static_cast<float>(right - left) * grid.spacing);
    const float dz = (field.vertex(i, south) - field.vertex(i, north)) /
                     (static_cast<float>(south - north) * grid.spacing);
    return Sample{0, dx, dz}.normal();
}
} // namespace

std::vector<Section> build_sections(const Field& field) {
    constexpr int size = 200;
    static_assert((size + 1) * (size + 1) <= 65536);
    const Grid grid = field.grid();
    std::vector<Section> result;
    for (int z = 0; z < grid.nz; z += size)
        for (int x = 0; x < grid.nx; x += size) {
            auto& section = result.emplace_back();
            const int w = std::min(size, grid.nx - x), d = std::min(size, grid.nz - z);
            section.positions.reserve(static_cast<std::size_t>(3 * (w + 1) * (d + 1)));
            section.normals.reserve(static_cast<std::size_t>(3 * (w + 1) * (d + 1)));
            section.indices.reserve(static_cast<std::size_t>(w * d * 6));
            for (int j = 0; j <= d; ++j)
                for (int i = 0; i <= w; ++i) {
                    const float px = static_cast<float>(x + i) * grid.spacing - grid.half_x();
                    const float pz = static_cast<float>(z + j) * grid.spacing - grid.half_z();
                    const auto n = vertex_normal(field, x + i, z + j);
                    section.positions.insert(section.positions.end(), {px, field.vertex(x + i, z + j), pz});
                    section.normals.insert(section.normals.end(), {n.x, n.y, n.z});
                    if (i == w || j == d) continue;
                    // Same NE-SW split as Field::sample, counterclockwise from above.
                    const int a = j * (w + 1) + i, b = a + 1, c = a + w + 1, e = c + 1;
                    for (int index : {a, c, b, b, c, e})
                        section.indices.push_back(static_cast<unsigned short>(index));
                }
        }
    return result;
}
} // namespace terrain
