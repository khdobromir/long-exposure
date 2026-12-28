#pragma once

#include "region.hpp"
#include "exploration.hpp"

#include <map>

namespace survey {
inline Vector3 position(const terrain::Section& mesh, std::size_t i) {
    return {mesh.positions.at(i * 3), mesh.positions.at(i * 3 + 1), mesh.positions.at(i * 3 + 2)};
}

struct CoastAudit {
    int invalid{}, seams{}, blocked{}, flooded{};
    float port_grade{};
    std::size_t bytes{}, triangles{};
    bool good() const { return !(invalid || seams || blocked || flooded) && port_grade < 1.6f; }

    void geometry(const terrain::Section& s, bool land, bool water) {
        bytes += (s.positions.size() + s.normals.size()) * sizeof(float) +
                 s.indices.size() * sizeof(unsigned short);
        triangles += s.indices.size() / 3;
        invalid += s.positions.size() != s.normals.size() || s.indices.size() % 3 != 0 ||
                   s.positions.size() / 3 > 65536;
        for (std::size_t i = 0; i < s.indices.size(); i += 3) {
            const auto a = position(s, s.indices.at(i)), b = position(s, s.indices.at(i + 1)),
                       c = position(s, s.indices.at(i + 2));
            const auto n = Vector3CrossProduct(b - a, c - a);
            if (!std::isfinite(Vector3LengthSqr(n)) || Vector3LengthSqr(n) < 1e-10f ||
                ((land || water) && n.y <= 0))
                ++invalid;
            if (water && (a.y != 0 || b.y != 0 || c.y != 0)) ++invalid;
            if (!land) continue;
            for (auto p : {a, b, c}) {
                if (p.z <= -780 && p.z >= -945 && p.x >= -360 && p.x <= 60)
                    port_grade = std::max(port_grade, std::abs(n.z / n.y));
                if (p.z >= -495 && p.z <= -260 && std::abs(p.x) <= 200 && p.y > 0) ++flooded;
                if (p.z >= -181 && p.z <= -164 && std::abs(p.x) <= 400 && p.y < 1.99f) ++flooded;
                if (std::max(std::abs(p.x), std::abs(p.z)) < 200) ++invalid;
            }
        }
    }

    // Match directed edges, including each one-metre interval of the built district.
    void check(const terrain::Field& field, const coast::Region& region) {
        using Key = std::array<float, 6>;
        std::map<Key, int> boundary;
        const auto add = [&](Vector3 a, Vector3 b) {
            const bool x = a.x == b.x;
            if (!x && a.z != b.z) return;
            const float r = std::abs(x ? a.x : a.z);
            if (r != 200 && r != 600 && r != 1500 && r != 3300) return;
            if (std::max({std::abs(a.x), std::abs(a.z), std::abs(b.x), std::abs(b.z)}) > r) return;
            if (std::max(a.y, b.y) < 0) return;
            const bool reverse = a.x + a.z > b.x + b.z;
            if (reverse) std::swap(a, b);
            boundary[{a.x, a.y, a.z, b.x, b.y, b.z}] += reverse ? -1 : 1;
        };
        for (int i = 0; i < 400; i++) {
            const float v = static_cast<float>(i - 200);
            add({-200, field.vertex(0, i), v}, {-200, field.vertex(0, i + 1), v + 1});
            add({200, field.vertex(400, i + 1), v + 1}, {200, field.vertex(400, i), v});
            add({v, field.vertex(i, 400), 200}, {v + 1, field.vertex(i + 1, 400), 200});
            add({v + 1, field.vertex(i + 1, 0), -200}, {v, field.vertex(i, 0), -200});
        }
        const auto edges = [&](const terrain::Section& s) {
            for (std::size_t i = 0; i < s.indices.size(); i += 3)
                for (std::size_t j = 0; j < 3; j++)
                    add(position(s, s.indices.at(i + j)), position(s, s.indices.at(i + (j + 1) % 3)));
        };
        for (auto& ring : region.land) {
            geometry(ring, true, false);
            edges(ring);
        }
        geometry(region.water, false, true);
        geometry(region.port.surface, false, false);
        bytes += region.port.material.size() * sizeof(float);
        edges(region.port.surface);
        for (auto& [key, count] : boundary) seams += count != 0;
        for (float x : {region.approaches.x, region.approaches.y}) {
            Observer visitor(field, {{x, 0, -172}});
            for (bool forward : {true, false}) {
                for (int i = 0; i < 225; i++) {
                    visitor.update({.forward = forward, .back = !forward, .fast = true}, .1f, true, {},
                                   &field);
                    auto p = visitor.view().position;
                    if (!forward && p.z >= -172) break;
                    if (forward && p.z < coast::quay(x) + 2.5f && p.z > coast::quay(x) + .6f) break;
                    if (p.y != 3.65f || p.x != x || p.z <= coast::quay(x)) ++blocked;
                }
                auto p = visitor.view().position;
                if (forward ? p.z > coast::quay(x) + 2.5f : p.z < -172) ++blocked;
            }
        }
    }
};
} // namespace survey
