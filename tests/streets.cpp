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
    check(d.shortcuts.size() > d.stairs.size() && d.stairs.size() >= 2, "Missing passages or flights");
    for (auto link : d.shortcuts) {
        const auto& e = g.edges.at(link.edge);
        check(pedestrian(e.kind) && link.saved >= 36 && link.before / e.distance >= 1.8f &&
                  std::abs(link.before - e.distance - link.saved) < 0.001f,
              "Trivial shortcut");
        const auto vehicle = distances(g, e.from, false), walk = distances(g, e.from, true);
        check(std::isfinite(vehicle[e.to]) && vehicle[e.to] >= link.before - 0.01f &&
                  walk[e.to] <= e.distance + 0.001f,
              "Permissions");
    }
    Graph tiny;
    auto u = tiny.add({{}, 0}), v = tiny.add({{3, 0}, 4}), w = tiny.add({{10, 0}, 5});
    tiny.connect({u, v, Class::stair, stair, {tiny.nodes[u].site, tiny.nodes[v].site}});
    check(distances(tiny, u, true)[v] == 5 && !std::isfinite(distances(tiny, u, false)[v]) &&
              !std::isfinite(distances(tiny, u, true)[w]),
          "Disconnected destinations");
    check(!fit_stairs({{}, 0}, {{1, 0}, 10}, 2) && !fit_stairs({{}, 0}, {{20, 0}, 0}, 2),
          "Infeasible stairs");
    for (const auto& s : d.stairs) {
        float rise = s.level(1) - s.low;
        check(s.height(0) == s.low && s.height(s.run()) == s.high && s.tread >= 0.25f && s.tread <= 0.4f &&
                  rise >= 0.12999f && rise <= 0.19001f,
              "Stair dimensions");
        for (int i = 1; i <= s.steps; ++i)
            check(std::abs(s.level(i) - s.level(i - 1) - rise) < 0.00001f, "Unequal risers");
        for (int i = 1; i < s.flights; ++i)
            check(s.height(s.end(i - 1)) == s.height(s.begin(i)) &&
                      std::abs(s.begin(i) - s.end(i - 1) - s.landing) < 1e-5f,
                  "Broken landing");
    }
}
