#include "streets.hpp"
#include <stdexcept>

#include <raymath.h>

#include <cmath>

namespace streets {
float Stairway::level(int step) const {
    return std::lerp(low, high, static_cast<float>(step) / static_cast<float>(steps));
}

float Stairway::begin(int flight) const {
    return static_cast<float>(first(flight)) * tread + static_cast<float>(flight) * landing;
}

float Stairway::end(int flight) const {
    return static_cast<float>(first(flight + 1)) * tread + static_cast<float>(flight) * landing;
}

float Stairway::height(float s) const {
    for (int f = 0; f < flights; ++f) {
        if (s <= begin(f)) return level(first(f));
        if (s < end(f))
            return std::lerp(level(first(f)), level(first(f + 1)), (s - begin(f)) / (end(f) - begin(f)));
    }
    return high;
}

Vector2 Stairway::at(float s, float lateral) const {
    return start + axis * s + Vector2{-axis.y, axis.x} * lateral;
}

std::optional<Stairway> fit_stairs(roads::Point bottom, roads::Point top, float width) {
    const float rise = top.height - bottom.height, run = Vector2Distance(bottom.xz, top.xz);
    if (!(rise > 0 && run > 0 && width >= 1.2f && width <= 3)) return {};
    std::optional<Stairway> best;
    float score = roads::blocked;
    for (int n = 6; n <= 180; ++n) {
        const float count = static_cast<float>(n), riser = rise / count;
        if (riser < 0.13f || riser > 0.19f) continue;
        const int flights = (n + 14) / 15;
        const float tread = (run - Stairway::landing * static_cast<float>(flights - 1)) / count;
        if (tread < 0.25f || tread > 0.4f) continue;
        const float error = std::abs(riser - 0.16f) + 0.25f * std::abs(tread - 0.33f);
        if (error >= score) continue;
        score = error;
        best = Stairway{bottom.xz, (top.xz - bottom.xz) / run, bottom.height, top.height, tread, width, n,
                        flights};
    }
    return best;
}

terrain::Section build_stairs(std::span<const Stairway> stairs) {
    terrain::Section mesh;
    const auto face = [&](Vector3 a, Vector3 b, Vector3 c, Vector3 d) {
        const auto first = mesh.positions.size() / 3;
        if (first > 65532) throw std::length_error("Stair mesh exceeds index range");
        auto n = Vector3Normalize(Vector3CrossProduct(b - a, c - a));
        for (auto p : {a, b, c, d}) {
            mesh.positions.insert(mesh.positions.end(), {p.x, p.y, p.z});
            mesh.normals.insert(mesh.normals.end(), {n.x, n.y, n.z});
        }
        for (unsigned i : {0u, 1u, 2u, 0u, 2u, 3u})
            mesh.indices.push_back(static_cast<unsigned short>(first + i));
    };
    for (const auto& stairspec : stairs) {
        const float w = 0.5f * stairspec.width;
        const auto point = [&](float s, float side, float y) {
            auto p = stairspec.at(s, side);
            return Vector3{p.x, y, p.y};
        };
        const auto wall = [&](float s, float low, float high) {
            face(point(s, -w, low), point(s, w, low), point(s, w, high), point(s, -w, high));
        };
        const auto deck = [&](float s, float t, float y) {
            const auto a = point(s, -w, y), b = point(s, w, y), c = point(t, w, y), d = point(t, -w, y);
            const Vector3 drop{0, 0.95f, 0};
            face(a, b, c, d);
            face(a - drop, a, d, d - drop);
            face(c - drop, c, b, b - drop);
        };
        wall(-stairspec.pad, stairspec.low - 0.8f, stairspec.low);
        deck(-stairspec.pad, 0, stairspec.low);
        for (int f = 0; f < stairspec.flights; ++f) {
            for (int i = stairspec.first(f); i < stairspec.first(f + 1); ++i) {
                const auto station = [&](int k) {
                    return static_cast<float>(k) * stairspec.tread +
                           static_cast<float>(f) * stairspec.landing;
                };
                wall(station(i), stairspec.level(i), stairspec.level(i + 1));
                deck(station(i), station(i + 1), stairspec.level(i + 1));
            }
            const float until =
                f + 1 == stairspec.flights ? stairspec.run() + stairspec.pad : stairspec.begin(f + 1);
            deck(stairspec.end(f), until, stairspec.level(stairspec.first(f + 1)));
        }
        wall(stairspec.run() + stairspec.pad, stairspec.high, stairspec.high - 0.8f);
    }
    return mesh;
}
} // namespace streets
