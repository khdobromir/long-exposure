#include "land.hpp"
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
} // namespace
int main() {
    geometry();
}
