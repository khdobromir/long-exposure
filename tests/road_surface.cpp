#include "road_surface.hpp"
#include "exploration.hpp"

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

void passage_end() {
    const terrain::Grid grid{40, 40, 1};
    const terrain::Field flat(grid, std::vector<float>(grid.count()));
    const Point a{{-6, 0}, 0}, b{{6, 0}, 0};
    Graph graph;
    graph.add(a);
    graph.add(b);
    graph.connect({0, 1, Class::passage, {2, 0.15f, 0.25f, 0, 0}, {a, b}});
    const auto surface = integrate(flat, graph);
    // Beyond a mouth, interpolating signed radial distances creates a second strip of paving.
    for (int x : {-8, 0, 8})
        for (int z : {-1, 0, 1}) {
            const auto i = static_cast<Id>((z + 20) * (grid.nx + 1) + x + 20);
            const auto& finish = surface.pavement.at(i);
            check(finish.path_offset == static_cast<float>(z), "Footway offset changed at the end");
            check(finish.station == -static_cast<float>(std::clamp(x + 6, 0, 12)),
                  "Drainage station at passage end");
            if (x != 0) check(finish.inset[5] < 0, "Missing end cap");
        }
}

void returning_bend() {
    const terrain::Grid grid{40, 40, 1};
    const terrain::Field flat(grid, std::vector<float>(grid.count()));
    const Point a{{-6, -12}, -0.6f}, b{{6, -12}, 0.6f};
    Graph graph;
    graph.add(a);
    graph.add(b);
    graph.connect({0, 1, Class::residential, designs[2],
                   {a, {{-6, 12}, -0.6f}, {{6, 12}, 0.6f}, b}});
    const auto surface = integrate(flat, graph);
    check(std::abs(surface.field.sample(0, 0).height) < 0.0001f,
          "Equal-distance shoulders of a returning road must blend symmetrically");
}

void walking(const Network& network, const terrain::Field& field) {
    const auto& graph = network.graph;
    const auto& node = graph.nodes[network.anchors[overlook].node];
    const auto& line = graph.edges[node.incident.front()].line;
    auto first = line.front().xz;
    Observer player(field, {{first.x, 0, first.y}, 0, -11, 48});
    const auto check_eye = [&](const terrain::Field& ground) {
        const auto p = player.view().position;
        const float h = ground.sample(p.x, p.z).height;
        check(player.aerial() ? p.y >= h + tuning::radius && p.y <= h + tuning::ceiling
                              : std::abs(p.y - h - tuning::eye) < 0.0001f,
              "Walking clearance");
    };
    // Trace an actual bend from the overlook, then cross the verge.
    for (Id i = 1; i < 110; ++i) {
        const auto p = player.view().position;
        const auto dir = line[i].xz - Vector2{p.x, p.z};
        const float yaw = std::atan2(dir.x, -dir.y) * RAD2DEG;
        for (int frame = 0; frame < 4; ++frame) {
            player.update({.forward = true, .mouse = {(yaw - player.view().yaw) / tuning::sensitivity, 0}},
                          0.1f, true, {}, &field);
            check_eye(field);
        }
        check(std::abs(player.view().position.y - p.y) < 0.18f, "Vertical jump along road");
    }
    for (int i = 0; i < 80; ++i) {
        const auto before = player.view().position;
        player.update({.right = true}, 0.05f, true, {}, &field);
        check_eye(field);
        check(std::abs(player.view().position.y - before.y) < 0.13f, "Discontinuous verge");
    }
    const auto original = terrain::generate(43);
    const auto replacement = integrate(original, roads::generate(original).graph);
    const auto saved = player.view();
    player.resettle(replacement.field);
    check_eye(replacement.field);
    player.update({.toggle = true}, 0.02f, true, {}, &replacement.field);
    player.resettle(field); // during lift
    check_eye(field);
    for (int i = 0; i < 20; ++i)
        player.update({.forward = true, .up = true, .fast = true}, 0.1f, true, {}, &field);
    const auto flying = player.view();
    player.resettle(replacement.field);
    check_eye(replacement.field);
    check(player.aerial() && player.view().position.x == flying.position.x &&
              player.view().position.z == flying.position.z,
          "Airborne rebuild moved horizontally");
    player.update({.toggle = true}, 0.05f, true, {}, &replacement.field);
    player.resettle(field);
    player.update({}, 0.1f, true, {}, &field);
    player.resettle(replacement.field); // during fade-in
    for (int i = 0; i < 3; ++i)
        player.update({}, 0.1f, true, {}, &replacement.field);
    check_eye(replacement.field);
    const auto restored = player.view();
    check(!player.aerial() && restored.position.x == saved.position.x &&
              restored.position.z == saved.position.z && restored.yaw == saved.yaw &&
              restored.pitch == saved.pitch && restored.fov == saved.fov,
          "Saved viewpoint lost across rebuilds");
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
        check(road.minor.size() == 4 * n && road.bands.size() == 4 * n && road.paint.size() == 2 * n &&
                  road.grading.size() == 2 * n,
              "Incomplete road material");
        for (const auto* values : {&road.bands, &road.paint, &road.grading})
            for (float v : *values)
                check(std::isfinite(v), "Nonfinite road attribute");
    }
    check(std::ranges::all_of(used, [](bool b) { return b; }), "Hole in surface");
}
} // namespace

int main() {
    passage_end();
    returning_bend();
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
    walking(n, a.field);
}
