#include "road_surface.hpp"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
using namespace roads;

void check(bool pass, const char* message) {
    if (!pass) {
        std::puts(message);
        std::exit(1);
    }
}

void contact(const Graph& graph, const Surface& surface) {
    const auto& field = surface.field;
    check(surface.invalid_grades == 0, "Hard grade violation on built surface");
    for (const auto& edge : graph.edges) {
        for (Id i = 1; i < edge.line.size(); ++i) {
            const auto a = edge.line[i - 1], b = edge.line[i];
            const auto d = b.xz - a.xz;
            for (int j = 0; j < 12; ++j) {
                const float t = (static_cast<float>(j) + 0.5f) / 12;
                const auto p = Vector2Lerp(a.xz, b.xz, t);
                const auto sample = field.sample(p.x, p.y);
                check(std::abs(sample.directional(d)) < edge.design.limit &&
                          std::abs(sample.height - std::lerp(a.height, b.height, t)) < 0.05f,
                      "Contact drift or grade spike");
            }
        }
    }
}

void partition(const Surface& surface) {
    auto sections = terrain::build_sections(surface.field);
    const auto roads = extract_roads(surface, sections);
    const auto grid = surface.field.grid();
    std::vector<bool> used(static_cast<Id>(grid.nx * grid.nz * 2));
    const auto inspect = [&](const terrain::Section& s) {
        const auto vertex = [&](Id k) {
            const Id start = 3u * s.indices[k];
            check(start + 2 < s.positions.size() && s.positions.size() == s.normals.size(),
                  "Invalid mesh index");
            const Vector3 n{s.normals[start], s.normals[start + 1], s.normals[start + 2]};
            check(n.y > 0 && std::abs(Vector3Length(n) - 1) < 0.0001f, "Invalid normal");
            return Vector3{s.positions[start], s.positions[start + 1], s.positions[start + 2]};
        };
        check(s.indices.size() % 3 == 0, "Partial road triangle");
        for (Id i = 0; i < s.indices.size(); i += 3) {
            const auto a = vertex(i), b = vertex(i + 1), c = vertex(i + 2);
            const auto p = (a + b + c) / 3.f;
            check(Vector3CrossProduct(b - a, c - a).y == 1 && grid.contains(p.x, p.z) &&
                      std::abs(surface.field.sample(p.x, p.z).height - p.y) < 0.0001f,
                  "Winding or collision disagreement");
            const float x = p.x + grid.half_x(), z = p.z + grid.half_z();
            const auto index = 2 * (static_cast<Id>(z) * static_cast<Id>(grid.nx) + static_cast<Id>(x)) +
                               static_cast<Id>(x - std::floor(x) > 0.5f);
            check(!used.at(index), "Duplicate triangle");
            used[index] = true;
        }
    };
    for (const auto& s : sections)
        inspect(s);
    check(!roads.empty(), "Empty road mesh");
    for (const auto& road : roads) {
        inspect(road.surface);
        const auto n = road.surface.positions.size() / 3;
        check(road.bands.size() == 4 * n && road.paint.size() == 2 * n && road.grading.size() == 2 * n,
              "Incomplete road material");
        for (const auto* values : {&road.bands, &road.paint, &road.grading})
            for (float v : *values)
                check(std::isfinite(v), "Nonfinite road attribute");
    }
    check(std::ranges::all_of(used, [](bool b) { return b; }), "Hole in surface");
}
} // namespace

int main() {
    const auto original = terrain::generate(42), untouched = original;
    const auto n = roads::generate(original);
    const auto a = integrate(original, n.graph), b = integrate(original, n.graph);
    const auto grid = original.grid();
    int changed = 0;
    for (int j = 0; j <= grid.nz; ++j)
        for (int i = 0; i <= grid.nx; ++i) {
            const float h = original.vertex(i, j), y = a.field.vertex(i, j);
            check(untouched.vertex(i, j) == h && y == b.field.vertex(i, j), "Accumulated deformation");
            const Vector2 p{static_cast<float>(i) - grid.half_x(), static_cast<float>(j) - grid.half_z()};
            const auto& finish = a.pavement[static_cast<Id>(j * (grid.nx + 1) + i)];
            if (std::ranges::max(finish.inset) <= -5 || p.y <= terrain::coast.foot ||
                Vector2Distance(p, terrain::coast.terraces.front().center) <= 6)
                check(y == h, "Changed protected terrain or escaped shoulder");
            check(std::abs(y - h) <= 2.101f, "Excessive earthwork");
            changed += h != y;
        }
    check(changed > 1000 && changed < 40000, "No grading or widespread deformation");
    contact(n.graph, a);
    partition(a);
}
