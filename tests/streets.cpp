#include "streets.hpp"
#include "road_geometry.hpp"
#include "road_surface.hpp"

#include <raymath.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
using namespace streets;

void check(bool pass, const char* message) {
    if (!pass) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

void directions() {
    for (float slope : {0.f, 1e-8f, 0.11f, 0.25f}) {
        terrain::Grid grid{40, 40, 1};
        std::vector<float> heights;
        for (int j = 0; j <= grid.nz; ++j)
            for (int i = 0; i <= grid.nx; ++i)
                heights.push_back(slope * static_cast<float>(i));
        terrain::Field field(grid, std::move(heights));
        const auto g = guidance(field, {}, {1, 1}, 10);
        const auto reverse = guidance(field, {}, {-1, -1}, 10);
        check(g.axis == reverse.axis && std::abs(Vector2Length(g.axis) - 1) < 1e-5f, "Unstable street axis");
        if (slope < 0.01f) check(g.axis.x > 0.9f && g.hillside == 0, "Flat corridor");
        if (slope == 0.11f) check(g.hillside > 0 && g.hillside < 1, "Field transition");
        if (slope > 0.2f) check(std::abs(g.axis.x) < 1e-5f && g.hillside == 1, "Contour tangent");
    }
}
} // namespace

int main() {
    directions();
    const auto f = terrain::generate(42);
    const auto n = roads::generate(f);
    const auto d = grow(f, n.graph, 42), again = grow(f, n.graph, 42);
    const auto& g = d.graph;
    check(n.graph.edges.size() == 13 && g.components() == 1 && g.edges.size() == again.graph.edges.size() &&
              d.streets > 15 && d.streets <= 85 && d.loops >= 3 && d.rejected > 0,
          "Growth or repeatability");
    for (auto marker : n.anchors)
        check(g.nodes.at(marker.node).site.xz == n.graph.nodes.at(marker.node).site.xz, "Anchor moved");
    bool west = false, east = false;
    for (Id i = 0; i < g.edges.size(); ++i) {
        const auto& e = g.edges[i];
        const auto& other = again.graph.edges[i];
        check(e.kind == other.kind && e.from == other.from && e.to == other.to &&
                  e.distance == other.distance && e.line.size() == other.line.size(),
              "Different edges");
        for (Id j = 0; j < e.line.size(); ++j)
            check(e.line[j].xz == other.line[j].xz && e.line[j].height == other.line[j].height,
                  "Different samples");
        check(g.nodes.at(e.from).site.xz == e.line.front().xz &&
                  g.nodes.at(e.to).site.xz == e.line.back().xz && e.from != e.to &&
                  e.distance >= e.length - 0.001f,
              "Split or distance error");
        if (e.kind < Class::local || pedestrian(e.kind)) continue;
        check(e.length >= 6 && e.peak_grade <= e.design.limit && e.min_radius >= e.design.radius &&
                  roads::valid_path(e.line, f, {{e.line.front().xz}, {e.line.back().xz}, e.design}, {}),
              "Invalid local path");
        for (auto point : e.line)
            if (point.height > 25) {
                west |= point.xz.x < 0;
                east |= point.xz.x > 0;
            }
    }
    check(west && east && !roads::integrate(f, g).invalid_grades, "Missing hill or excessive grade");
}
