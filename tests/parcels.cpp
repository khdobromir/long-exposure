#include "parcels.hpp"
#include "road_surface.hpp"
#include "exploration.hpp"
#include "parcel_checks.hpp"
#include <iostream>
#include <cstdlib>

namespace {
using namespace parcels;
void check(bool ok, const char* message) {
    if (!ok) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}
Quad box(float x, float z, float w, float h) {
    return {{{x, z}, {x + w, z}, {x + w, z + h}, {x, z + h}}};
}
void geometry() {
    terrain::Section preview;
    preview.positions = {0, 0, 0, 0, 0, 1, 1, 0, 0};
    preview.normals = {0, 1, 0, 0, 1, 0, 0, roads::blocked, 0};
    preview.indices = {0, 1, 2};
    survey::Coverage audit;
    audit.add(preview, false);
    check(audit.invalid && audit.area == 0, "nonfinite preview normal");
    const auto a = box(-3, -3, 6, 6);
    check(valid(a) && !valid(box(0, 0, -1, 1)) && !valid(box(0, 0, 0.00001f, 5)), "winding and duplicates");
    auto bow = a;
    std::swap(bow[0], bow[1]);
    check(!valid(bow) && !valid({{{0, 0}, {1, 0}, {2, 0.000001f}, {0, 1}}}), "crossing and collinear edges");
    check(!overlaps(a, box(3, 0, 1, 1)) && overlaps(a, box(2.99f, 0, 1, 1)), "touch versus overlap");
    terrain::Grid grid{60, 60};
    terrain::Field field(grid, std::vector<float>(grid.count()));
    roads::Graph graph;
    auto edge = [&](Vector2 p, Vector2 q) {
        graph.connect(
            {graph.add({p, 0}), graph.add({q, 0}), roads::Class::lane, streets::lane, {{p, 0}, {q, 0}}});
    };
    edge({-15, -15}, {15, -15});
    edge({15, -15}, {15, 15});
    edge({15, 15}, {-15, 15});
    edge({-15, 15}, {-15, -15});
    edge({0, 15}, {0, 6});
    edge({-2, -2}, {2, -2});
    const auto map = extract(field, graph);
    check(map.regions.size() == 2 && map.regions[0].open && !map.regions[1].open, "loop and open land");
    check(!map.region(a) && map.region(box(-10, 6, 4, 5)) == map.region(box(6, 6, 4, 5)),
          "hole and concave dead end");
    check(!map.region(box(28, 0, 5, 4)) && !map.region(box(14, -2, 2, 1)), "boundary and road");
    edge({15, 0}, {28, 4});
    edge({15, 0}, {28, 7});
    check(!extract(field, graph).region(box(22, 3, 1, 1)), "acute narrow corridor");
}

void earthwork() {
    terrain::Grid grid{32, 32};
    for (float sign : {-1.f, 1.f}) {
        std::vector<float> heights(grid.count());
        // Six half-square-metre triangles meet the centre. Each has mean relief 1/3 m.
        heights[grid.count() / 2] = sign;
        terrain::Field field(grid, std::move(heights));
        Site site{};
        site.origin = {0, -4 - Site::strip};
        site.tangent = {1, 0};
        site.inward = {0, 1};
        site.width = site.depth = 8 + 2 * Site::strip;
        site.clearance = 2;
        site.use = Use::house;
        Plan plan;
        check(!fit(site, field, plan, 42) && site.level == 0, "flat foundation around local relief");
        check(std::abs(site.cut - std::max(sign, 0.f)) < .01f &&
                  std::abs(site.fill - std::max(-sign, 0.f)) < .01f,
              "integrate one cubic metre of local relief");
    }
}

void corner_collision() {
    terrain::Grid grid{32, 32};
    terrain::Field field(grid, std::vector<float>(grid.count()));
    Plan plan;
    plan.map.grid = grid;
    Site s{};
    s.origin = {0, 0};
    s.tangent = {1, 0};
    s.inward = {0, 1};
    s.width = 8;
    s.depth = 9;
    s.level = 1.5f;
    s.gate = {0, 0, 3, 1.3f, 9};
    plan.sites.push_back(s);
    plan.bins.resize(16, {0});
    build_walls(plan, field);
    field.develop(std::move(plan));
    Observer side(field, {{5, 0, 4}, -135});
    for (int i = 0; i < 12; ++i)
        side.update({.forward = true, .fast = true}, .1f, true, {}, &field);
    check(side.view().position.x > 3.9f && side.view().position.z > 6, "slide along return");
    Observer corner(field, {{5, 0, 10}, -45});
    for (int i = 0; i < 15; ++i)
        corner.update({.forward = true, .fast = true}, .1f, true, {}, &field);
    check(corner.view().position.x > 3.64f && corner.view().position.z > 8.64f, "outside corner");
    Observer inside(field, {{0, 0, 7}, 180});
    for (int i = 0; i < 15; ++i)
        inside.update({.forward = true, .fast = true}, .1f, true, {}, &field);
    check(inside.view().position.z < 8.35f && inside.view().position.y > 3, "drop protection");
    inside.update({.back = true, .precise = true}, .1f, true, {}, &field);
    const auto saved = inside.view().position;
    check(saved.z < 8.31f, "precision retreat");
    inside.update({.toggle = true}, .1f, true, {}, &field);
    inside.update({.forward = true, .fast = true}, .1f, true, {}, &field);
    inside.update({.toggle = true}, .1f, true, {}, &field);
    for (int i = 0; i < 4; i++)
        inside.update({}, .1f, true, {}, &field);
    check(inside.view().position == saved, "restore platform after flight");
    terrain::Field fresh(grid, std::vector<float>(grid.count(), .2f));
    inside.resettle(fresh);
    check(std::abs(inside.view().position.y - 1.85f) < 1e-5f, "replacement surface");
    Observer near(fresh, {{3.63f, 0, 5}});
    near.resettle(field);
    check(near.view().position.x < 3.35f, "new wall clearance");
}

void oblique_slide() {
    terrain::Grid grid{32, 32};
    terrain::Field field(grid, std::vector<float>(grid.count()));
    Plan plan;
    plan.map.grid = grid;
    Site s{};
    s.tangent = Vector2Normalize({1, 1});
    s.inward = {-s.tangent.y, s.tangent.x};
    s.width = 12;
    s.depth = 9;
    s.level = 1.5f;
    s.gate = {0, 0, 3, 1.3f, 9};
    plan.sites.push_back(s);
    plan.bins.resize(16, {0});
    build_walls(plan, field);
    field.develop(std::move(plan));
    const auto p = s.at(6, 1);
    Observer player(field, {{p.x, 0, p.y}, -90});
    for (int i = 0; i < 60; ++i)
        player.update({.forward = true}, 1.f / 60, true, {}, &field);
    auto v = player.view().position;
    auto q = s.local({v.x, v.z});
    check(q.x > 5.92f && q.y > 2, "oblique sliding speed");
}

void walk(terrain::Field& field, Plan p) {
    field.develop(std::move(p));
    const auto& plan = *field.development();
    int walls = 0;
    for (const auto& s : plan.sites) {
        const auto start = s.at(s.gate.x, -s.clearance);
        const float yaw = std::atan2(s.inward.x, -s.inward.y) * RAD2DEG;
        Observer observer(field, {{start.x, 0, start.y}, yaw});
        auto view = [&]() {
            auto q = observer.view().position;
            return s.local({q.x, q.z});
        };
        float last = observer.view().position.y;
        for (int i = 0; i < 60 && view().y < s.gate.run + .55f; ++i) {
            observer.update({.forward = true}, i % 2 ? .1f : .04f, true, {}, &field);
            float h = observer.view().position.y;
            check(std::abs(h - last) < .155f, "smooth entrance");
            last = h;
        }
        check(view().y >= s.gate.run + .55f && std::abs(last - s.level - tuning::eye) < .0001f,
              "walk to platform");
        for (int i = 0; i < 80 && view().y > -s.clearance; ++i) {
            observer.update({.back = true}, i % 2 ? .03f : .07f, true, {}, &field);
            float h = observer.view().position.y;
            check(std::abs(h - last) < .155f, "smooth return to street");
            last = h;
        }
        check(view().y <= -s.clearance && std::abs(view().x - s.gate.x) < .01f, "exit through gate");
        if (s.peak < 1) continue;
        const auto q = s.at(0, s.depth - 1);
        if (std::abs(field.sample(q.x, q.y).height - s.level) < .65f) continue;
        Observer stop(field, {{q.x, 0, q.y}, yaw});
        for (int k = 0; k < 13; ++k)
            stop.update({.forward = true, .fast = true}, .1f, true, {}, &field);
        auto eye = stop.view().position;
        check(plan.platform({eye.x, eye.z}) == &s, "wall or drop");
        ++walls;
    }
    check(walls > 5, "high edges exercised");
}

void check_district() {
    const auto base = terrain::generate(42);
    const auto roads = roads::generate(base);
    const auto d = streets::grow(base, roads.graph, 42);
    auto surface = roads::integrate(base, d.graph, terrain::coast, {}, d.stairs);
    const auto& field = surface.field;
    auto p = develop(field, d, 42);
    const auto again = develop(field, d, 42);
    check(p.sites.size() == again.sites.size() && !p.rejected.empty() && p.walls.size() == again.walls.size(),
          "repeat and rejection");
    for (Id i = 0; i < p.walls.size(); ++i) {
        const auto& a = p.walls[i];
        const auto& b = again.walls[i];
        check(a.a == b.a && a.b == b.b && a.inside_a == b.inside_a && a.inside_b == b.inside_b &&
                  a.outside_a == b.outside_a && a.outside_b == b.outside_b,
              "repeat wall geometry");
    }
    int west = 0, east = 0, tram = 0, lanes = 0, landings = 0, paths = 0, steps = 0;
    for (Id i = 0; i < p.sites.size(); ++i) {
        const auto& s = p.sites[i];
        const auto& other = again.sites[i];
        check(s.id == other.id && s.shape() == other.shape() && s.level == other.level &&
                  s.footprint == other.footprint && s.garden == other.garden && s.region == other.region &&
                  s.approach() == other.approach() && s.gate.steps == other.gate.steps &&
                  s.gate.run == other.gate.run && s.gate.height == other.gate.height,
              "repeat subdivision");
        auto kind = d.graph.edges.at(s.edge).kind;
        west += s.level > 18 && s.origin.x < 0;
        east += s.level > 18 && s.origin.x > 0;
        tram += kind == roads::Class::tram;
        lanes += kind == roads::Class::lane;
        paths += kind == roads::Class::passage;
        landings += s.landing;
        steps += s.gate.steps > 0;
        check(!s.vehicle || (!streets::pedestrian(kind) && kind != roads::Class::tram), "vehicle access");
        check(valid(s.shape()) && valid(s.footprint) && s.region > 0 && p.map.region(s.shape()) == s.region,
              "valid cell ownership");
        check(s.width >= 5 && s.depth >= 7 && s.peak <= 2.55f && s.gate.width >= 1.1f, "site limits");
        for (auto q : s.footprint) {
            auto v = s.local(q);
            check(p.platform(q) == &s && std::abs(v.x) < s.width / 2 - .55f &&
                      v.y > s.gate.run + Site::strip + .4f && v.y < s.rear(v.x) - .7f,
                  "contained and behind entry");
        }
        for (Id j = 0; j < i; ++j) {
            const auto& b = p.sites[j];
            check(s.id != b.id && !overlaps(s.shape(), b.shape()) && !overlaps(s.approach(), b.shape()) &&
                      !overlaps(s.shape(), b.approach()),
                  "unique and separate");
        }
    }
    check(std::ranges::any_of(p.sites, [](const auto& s) { return s.garden.has_value(); }),
          "concave rear gardens");
    check(!d.stairs.empty(), "district has stairs");
    const auto& stair = *std::ranges::max_element(d.stairs, {}, &streets::Stairway::run);
    for (int side : {-1, 1})
        check(std::ranges::any_of(p.sites, [&](const Site& s) {
            return s.landing && s.side == side && Vector2Distance(s.origin, stair.at(stair.run() / 2)) < 20;
        }), "long descent has reachable sites on both sides");
    auto sections = terrain::build_sections(field);
    auto road = roads::extract_roads(surface, sections);
    const auto mesh = build_meshes(p, sections, road);
    survey::Coverage coverage;
    for (auto& m : sections)
        coverage.add(m);
    for (auto& m : road)
        coverage.add(m.surface);
    for (auto& batch : mesh.terraces)
        coverage.add(batch.surface);
    check(!coverage.invalid && std::abs(coverage.area - 160000) < .1, "winding and total ground coverage");
    walk(surface.field, std::move(p));
    check(west > 10 && east > 10 && tram > 15 && lanes && paths && landings && steps,
          "both hills, shops and walking links");
}
} // namespace
int main() {
    geometry();
    earthwork();
    corner_collision();
    oblique_slide();
    check_district();
}
