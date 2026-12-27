#pragma once

#include "road_surface.hpp"
#include "road_geometry.hpp"

#include <raymath.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <iostream>
#include <string_view>

namespace survey {
using namespace roads;
using Clock = std::chrono::steady_clock;

inline double elapsed(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

// Independent check including non-neighboring segments of the same edge.
inline int crossings(const Graph& graph) {
    int count = 0;
    const auto side = [](Vector2 a, Vector2 b, Vector2 p) {
        return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
    };
    for (Id i = 0; i < graph.edges.size(); ++i) {
        const auto& first = graph.edges[i].line;
        for (Id j = 0; j <= i; ++j) {
            const auto& second = graph.edges[j].line;
            for (Id u = 1; u < first.size(); ++u) {
                auto a = first[u - 1].xz, b = first[u].xz;
                for (Id v = 1; v < second.size() && (i != j || v + 1 < u); ++v) {
                    auto c = second[v - 1].xz, d = second[v].xz;
                    if (std::max(a.x, b.x) < std::min(c.x, d.x) || std::max(c.x, d.x) < std::min(a.x, b.x) ||
                        std::max(a.y, b.y) < std::min(c.y, d.y) || std::max(c.y, d.y) < std::min(a.y, b.y))
                        continue;
                    const auto& e = graph.edges[i];
                    const auto& f = graph.edges[j];
                    if (i != j && ((u == 1 && ((v == 1 && e.from == f.from) ||
                                               (v + 1 == second.size() && e.from == f.to))) ||
                                   (u + 1 == first.size() && ((v == 1 && e.to == f.from) ||
                                                              (v + 1 == second.size() && e.to == f.to)))))
                        continue;
                    if (side(a, b, c) * side(a, b, d) <= 0 && side(c, d, a) * side(c, d, b) <= 0) ++count;
                }
            }
        }
    }
    return count;
}

inline int sightlines(const terrain::Field& field, Vector2 point) {
    const auto grid = field.grid();
    const float h = field.ground(point.x, point.y) + 1.65f;
    int clear = 0;
    for (float x = -grid.half_x(); x <= grid.half_x(); x += 10) {
        bool visible = true;
        for (int i = 1; i < 500; ++i) {
            const float t = static_cast<float>(i) / 500;
            const auto p = Vector2Lerp(point, {x, -165}, t);
            if (field.ground(p.x, p.y) > std::lerp(h, terrain::coast.plain, t)) {
                visible = false;
                break;
            }
        }
        clear += visible;
    }
    return clear;
}

// Independently walk the final triangulation in cell coordinates. The gradient
// is constant inside a triangle, even on very short pieces near a grid vertex.
void measure_surface(auto& grades, const Edge& edge, const terrain::Field& field) {
    const auto grid = field.grid();
    std::vector<double> cuts;
    for (Id i = 1; i < edge.line.size(); ++i) {
        const auto a = edge.line[i - 1].xz, b = edge.line[i].xz;
        const double x = (static_cast<double>(a.x) + grid.half_x()) / grid.spacing;
        const double z = (static_cast<double>(a.y) + grid.half_z()) / grid.spacing;
        const double u = (static_cast<double>(b.x) + grid.half_x()) / grid.spacing;
        const double v = (static_cast<double>(b.y) + grid.half_z()) / grid.spacing;
        cuts = {0, 1};
        const auto split = [&](double lo, double hi) {
            for (double s = std::floor(std::min(lo, hi)) + 1; s < std::max(lo, hi); ++s)
                cuts.push_back((s - lo) / (hi - lo));
        };
        split(x, u);
        split(z, v);
        split(x + z, u + v);
        std::ranges::sort(cuts);
        for (Id k = 1; k < cuts.size(); ++k) {
            if (cuts[k] == cuts[k - 1]) continue;
            const double t = (cuts[k] + cuts[k - 1]) / 2;
            const double px = std::lerp(x, u, t), pz = std::lerp(z, v, t);
            const double col = std::floor(px), row = std::floor(pz);
            const double offset = px - col + pz - row <= 1 ? 0.25 : 0.75;
            const auto face = field.sample(static_cast<float>((col + offset) * grid.spacing - grid.half_x()),
                                           static_cast<float>((row + offset) * grid.spacing - grid.half_z()));
            grades.add(edge, Vector2Distance(a, b) * (cuts[k] - cuts[k - 1]),
                       std::abs(face.directional(b - a)));
        }
    }
}

int run(int argc, char** argv, const char* program, auto header, auto report) {
    terrain::Seed first = 24, last = 55;
    const auto parse = [](std::string_view text, terrain::Seed& seed) {
        const auto end = text.data() + text.size();
        const auto result = std::from_chars(text.data(), end, seed);
        return result.ec == std::errc{} && result.ptr == end;
    };
    if (argc != 1 && (argc != 3 || !parse(argv[1], first) || !parse(argv[2], last) || first > last)) {
        std::cerr << "Usage: " << program << " [first last]\n";
        return 2;
    }
    header();
    std::cout.precision(9);
    bool success = true;
    for (auto seed = first;; ++seed) {
        if (!report(seed)) success = false;
        if (seed == last) break;
    }
    return success ? 0 : 1;
}
} // namespace survey
