#pragma once
#include "parcel_mesh.hpp"

namespace survey {
inline double area(const parcels::Quad& polygon) {
    double sum = 0;
    for (std::size_t i = 0; i < 4; i++) {
        auto a = polygon[i], b = polygon[(i + 1) % 4];
        sum += static_cast<double>(a.x) * b.y - static_cast<double>(a.y) * b.x;
    }
    return sum / 2;
}

struct Coverage {
    double area{};
    std::size_t vertices{}, triangles{}, bytes{};
    int invalid{};
    void add(const terrain::Section& mesh, bool count_area = true) {
        const auto vertex = [&](std::size_t n) {
            auto i = 3 * static_cast<std::size_t>(mesh.indices[n]);
            return Vector3{mesh.positions.at(i), mesh.positions.at(i + 1), mesh.positions.at(i + 2)};
        };
        vertices += mesh.positions.size() / 3;
        triangles += mesh.indices.size() / 3;
        bytes += (mesh.positions.size() + mesh.normals.size()) * sizeof(float) +
                 mesh.indices.size() * sizeof(unsigned short);
        const auto finite = [](float x) { return std::isfinite(x); };
        if (mesh.positions.size() != mesh.normals.size() || mesh.positions.size() % 3 ||
            mesh.indices.size() % 3 || !std::ranges::all_of(mesh.positions, finite) ||
            !std::ranges::all_of(mesh.normals, finite)) {
            ++invalid;
            return;
        }
        for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
            auto a = vertex(i), b = vertex(i + 1), c = vertex(i + 2);
            const auto normal = Vector3CrossProduct(b - a, c - a);
            if (!std::isfinite(normal.x + normal.y + normal.z) || normal.y < -.0001f) ++invalid;
            if (count_area) area += normal.y * .5;
        }
    }
};
} // namespace survey
