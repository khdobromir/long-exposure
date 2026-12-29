#include "exploration.hpp"
#include "survey.hpp"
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

void triangle_limits(terrain::Seed seed) {
    // Both sites clip a second face for micrometres. The latter also needs more projection passes.
    const auto f = terrain::generate(seed);
    const auto d = grow(f, roads::generate(f).graph, seed);
    const auto surface = roads::integrate(f, d.graph, terrain::coast, {}, d.stairs);
    struct Check {
        void add(const roads::Edge& edge, double, float grade) {
            check(grade <= edge.design.limit, "Missed surface triangle");
        }
    } validator;
    for (const auto& edge : d.graph.edges)
        if (edge.kind != Class::stair) survey::measure_surface(validator, edge, surface.field);
}

void collector_junctions() {
    const auto raw = terrain::generate(67);
    const auto district = grow(raw, roads::generate(raw).graph, 67);
    const auto surface = roads::integrate(raw, district.graph, terrain::coast, {}, district.stairs);
    // Opposite arms at the stair mouth and two oblique lanes. The design climbs at 7–9%.
    for (Id id : {105u, 82u, 78u}) {
        const auto& node = district.graph.nodes.at(id);
        const auto& arm = district.graph.edges.at(node.incident.front());
        check(arm.kind == Class::collector && node.incident.size() == 3, "Collector fixture");
        const auto next = arm.from == id ? arm.line[1] : arm.line[arm.line.size() - 2];
        const auto axis = Vector2Normalize(next.xz - node.site.xz);
        for (float offset : {-2.94f, -1.47f, 0.f, 1.47f, 2.94f}) {
            float last = 0, grade = 0;
            for (int i = -10; i <= 10; ++i) {
                const auto p = node.site.xz + axis * (.5f * static_cast<float>(i)) +
                               Vector2{-axis.y, axis.x} * offset;
                const float y = surface.field.ground(p.x, p.y);
                const float slope = 2 * (y - last);
                if (i > -9) check(std::abs(slope - grade) < .08f, "Buckled collector cross-section");
                grade = slope;
                last = y;
            }
        }
    }
    // Sample all the way to the level pad, including both sides of the oblique footway.
    for (Id id : {105u, 113u}) {
        const auto& node = district.graph.nodes.at(id);
        const auto& path = district.graph.edges.at(node.incident.back());
        check(path.kind == Class::stair && path.from == id, "Stair approach fixture");
        const auto axis = Vector2Normalize(path.line[1].xz - node.site.xz);
        for (float lateral : {-.93f, -.465f, 0.f, .465f, .93f}) {
            const auto start = node.site.xz + Vector2{-axis.y, axis.x} * lateral;
            float previous = surface.field.ground(start.x, start.y);
            for (int i = 1; i <= (id == 105 ? 24 : 16); ++i) {
                const auto p = start + axis * (.5f * static_cast<float>(i));
                const float y = surface.field.ground(p.x, p.y);
                const float limit = id == 105 ? .38f : std::abs(lateral) > .75f ? .36f : .35f;
                check(2 * std::abs(y - previous) < limit, "Steep stair approach");
                previous = y;
            }
        }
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
void climb(const terrain::Field& field, const Stairway& s) {
    for (float side : {0.f, 0.49f * s.width, -0.49f * s.width}) {
        float last = s.low;
        for (float t = -s.pad; t <= s.run() + s.pad; t += 0.04f) {
            auto p = s.at(t, side);
            const float h = field.ground(p.x, p.y);
            check(std::abs(h - s.height(t)) < 0.0001f && h >= last - 0.0001f && h - last < 0.032f &&
                      field.sample(p.x, p.y).height < h,
                  "Contact or terrain protrusion");
            last = h;
        }
    }
    for (float sign : {-1.f, 1.f}) {
        const auto start = s.at(sign > 0 ? -2 : s.run() + 2);
        Observer player(field,
                        {{start.x, 0, start.y}, std::atan2(s.axis.x * sign, -s.axis.y * sign) * RAD2DEG});
        const auto step = [&](Input input) {
            const auto was = player.view().position;
            player.update(input, 1.f / 60, true, {}, &field);
            const auto p = player.view().position;
            check(std::abs(field.ground(p.x, p.z) + tuning::eye - p.y) < 0.0001f &&
                      std::abs(was.y - p.y) < 0.07f,
                  "Stair movement discontinuity");
        };
        for (int i = 0; i < 60; ++i)
            step({.forward = true, .precise = true});
        for (int i = 0; i < 120; ++i)
            step({.forward = true});
        for (int i = 0; i < 10; ++i)
            step({});
        const auto stop = player.view().position;
        step({});
        check(player.view().position == stop, "Drift on stop");
        for (int i = 0; i < 30; ++i)
            step({.back = true});
        for (int i = 0; i < static_cast<int>(15 * s.run()) + 50; ++i)
            step({.forward = true, .fast = true});
        const auto p = player.view().position;
        const float distance = Vector2DotProduct(Vector2{p.x, p.z} - s.start, s.axis);
        check(sign > 0 ? distance > s.run() : distance < 0, "Failed to cross flights");
    }
    const auto mid = s.at(s.run() / 2);
    Observer player(field, {{mid.x, 0, mid.y}, 0});
    const auto saved = player.view().position;
    player.update({.toggle = true}, 0.1f, true, {}, &field);
    const auto other = terrain::generate(43);
    player.resettle(other);
    player.resettle(field);
    player.update({.toggle = true}, 0.1f, true, {}, &field);
    player.update({}, 0.1f, true, {}, &field);
    check(!player.aerial() && player.view().position == saved, "Saved stair position");
    player.resettle(other);
    check(player.view().position.y == other.sample(mid.x, mid.y).height + tuning::eye,
          "Stale walking height");
    for (float t = 0; t < s.run(); t += 0.5f) {
        float last = s.height(t);
        for (float u = 0; u < 2; u += 0.02f) {
            auto p = s.at(t, u);
            auto h = field.ground(p.x, p.y);
            check(std::abs(last - h) < 0.055f, "Side step");
            last = h;
        }
    }
}
} // namespace

int main() {
    directions();
    collector_junctions();
    triangle_limits(6);
    triangle_limits(102);
    {
        const auto hill = terrain::generate(111);
        const auto district = grow(hill, roads::generate(hill).graph, 111);
        const auto built = roads::integrate(hill, district.graph, terrain::coast, {}, district.stairs);
        const auto terrace = terrain::coast.terraces.front();
        check(survey::sightlines(built.field, terrace.center - Vector2{0, terrace.radius}) >= 40,
              "Rim view blocked by fill");
    }
    const auto f = terrain::generate(42);
    const auto n = roads::generate(f);
    const auto d = grow(f, n.graph, 42), again = grow(f, n.graph, 42);
    const auto& g = d.graph;
    check(n.graph.edges.size() == 13 && g.components() == 1 && g.edges.size() == again.graph.edges.size() &&
              d.streets > 15 && d.streets <= 85 && d.loops >= 3 && d.rejected > 0,
          "Growth or repeatability");
    for (auto marker : n.anchors)
        check(g.nodes.at(marker.node).site.xz == n.graph.nodes.at(marker.node).site.xz, "Anchor moved");
    check(survey::crossings(g) == 0, "Nonincident or duplicate intersection");
    for (Id i = 0; i < g.nodes.size(); ++i) {
        const auto& node = g.nodes[i];
        for (auto id : node.incident) {
            const auto& e = g.edges.at(id);
            check((e.from == i || e.to == i) && std::ranges::count(node.incident, id) == 1,
                  "Stale incidence");
        }
    }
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
                  g.nodes.at(e.from).site.height == e.line.front().height &&
                  g.nodes.at(e.to).site.height == e.line.back().height &&
                  std::ranges::contains(g.nodes.at(e.from).incident, i) &&
                  std::ranges::contains(g.nodes.at(e.to).incident, i) &&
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
    check(g.edges.size() + 1 == g.nodes.size() + static_cast<Id>(n.loops + d.loops) + d.shortcuts.size(),
          "Missing network cycle");
    for (auto link : d.shortcuts) {
        const auto& e = g.edges.at(link.edge);
        check(pedestrian(e.kind) && link.saved >= 60 && link.before / e.distance >= 2.1f &&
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
    const auto surface = roads::integrate(f, g, terrain::coast, {}, d.stairs);
    const auto mesh = build_stairs(d.stairs);
    check(!mesh.indices.empty() && mesh.positions.size() == mesh.normals.size(), "Stair mesh");
    for (Id i = 0; i < mesh.indices.size(); i += 3) {
        const auto position = [&](Id j, const std::vector<float>& data) {
            const auto k = 3u * mesh.indices.at(j);
            return Vector3{data.at(k), data.at(k + 1), data.at(k + 2)};
        };
        auto a = position(i, mesh.positions), b = position(i + 1, mesh.positions),
             c = position(i + 2, mesh.positions);
        auto normal = position(i, mesh.normals);
        check(std::abs(Vector3Length(normal) - 1) < 1e-4f &&
                  Vector3DotProduct(Vector3CrossProduct(b - a, c - a), normal) > 0 && normal.y >= -0.0001f,
              "Invalid stair winding");
    }
    for (const auto& s : d.stairs) {
        climb(surface.field, s);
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
