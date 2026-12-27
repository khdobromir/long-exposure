#include "parcels.hpp"
#include "road_surface.hpp"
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

void district() {
    const auto base = terrain::generate(42);
    const auto roads = roads::generate(base);
    const auto d = streets::grow(base, roads.graph, 42);
    auto surface = roads::integrate(base, d.graph, terrain::coast, {}, d.stairs);
    const auto& field = surface.field;
    auto p = develop(field, d, 42);
    const auto again = develop(field, d, 42);
    check(p.sites.size() == again.sites.size() && !p.rejected.empty(), "repeat and rejection");
    int west = 0, east = 0, tram = 0, lanes = 0, landings = 0, paths = 0, steps = 0;
    for (Id i = 0; i < p.sites.size(); ++i) {
        const auto& s = p.sites[i];
        const auto& other = again.sites[i];
        check(s.id == other.id && s.shape() == other.shape() && s.level == other.level &&
                  s.footprint == other.footprint && s.gate.steps == other.gate.steps,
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
    check(west > 10 && east > 10 && tram > 15 && lanes && paths && landings && steps,
          "both hills, shops and walking links");
}
} // namespace
int main() {
    geometry();
    district();
}
