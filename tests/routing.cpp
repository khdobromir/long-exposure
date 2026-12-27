#include "routing.hpp"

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

terrain::Field surface(auto height) {
    std::vector<float> heights;
    for (int z = -32; z <= 32; ++z)
        for (int x = -32; x <= 32; ++x)
            heights.push_back(height(static_cast<float>(x), static_cast<float>(z)));
    return {{64, 64, 1}, std::move(heights)};
}

Route compare(const terrain::Field& field, const Request& r) {
    auto path = route(field, r);
    auto reference = route(field, r, {}, true);
    check(path.failure == Failure::none && reference.failure == Failure::none &&
              std::abs(path.cost - reference.cost) < 0.001f && path.expanded <= reference.expanded,
          "A* and Dijkstra disagree");
    check(path.points.front() == r.from.point && path.points.back() == r.to.point, "Wrong terminal");
    float cost = 0;
    for (std::size_t i = 1; i < path.points.size(); ++i) {
        const auto a = path.points[i - 1], b = path.points[i];
        cost += segment_cost(field, r, a, b);
        if (i > 1) cost += turn_cost(a - path.points[i - 2], b - a, r.design);
    }
    check(std::abs(cost - path.cost) < 0.001f, "Path reconstruction or heading-dependent cost");
    return path;
}
} // namespace

int main() {
    const auto flat = surface([](float, float) { return 0.f; });
    const auto hill = surface([](float x, float) { return x * 0.4f; });
    const auto plane = surface([](float x, float) { return x * 0.06f; });
    const auto design = designs[2];
    const Request east{{{-16, 0}}, {{16, 0}}, design};
    check(compare(flat, east).cost == 32, "Flat detour");
    check(std::abs(compare(plane, east).cost - 32 * (1 + 0.42f * 0.25f)) < 0.001f, "Planar grade integral");
    check(segment_cost(hill, east, {-8, 0}, {8, 0}) == blocked, "Excessive climb");
    auto contour = compare(hill, {{{0, -16}}, {{0, 16}}, design});
    check(contour.cost > 32 && contour.cost < 43, "Contour or cross-slope cost");
    const auto ridge =
        surface([](float x, float z) { return std::abs(x) < 2 && std::abs(z) < 8 ? 3.f : 0.f; });
    check(segment_cost(ridge, east, {-6, 0}, {6, 0}) == blocked, "Missed intermediate peak");
    const auto detour = compare(ridge, {{{-24, 0}}, {{24, 0}}, design});
    check(detour.cost > 48 &&
              std::ranges::any_of(detour.points, [](Vector2 v) { return std::abs(v.y) >= 8; }),
          "Crossed ridge");
    const auto gap =
        surface([](float x, float z) { return std::abs(x) < 3 && std::abs(z - 8) > 5 ? 4.f : 0.f; });
    compare(gap, {{{-24, 0}}, {{24, 0}}, design});
    const auto island = surface([](float x, float z) { return x == 16 && z == 0 ? 4.f : 0.f; });
    check(route(island, east).failure == Failure::arrival, "Accepted unreachable goal");
    check(route(island, {east.to, east.from, design}).failure == Failure::departure, "Invalid departure");
    check(route(flat, east, {.budget = 1}).failure == Failure::budget, "Exceeded budget");
    check(route(flat, {{{-30, 0}}, {{24, 0}}, design}).failure == Failure::invalid,
          "Corridor outside terrain");
    const Disc park[]{{{0, 0}, 5}};
    auto constrained = compare(flat, {{{-24, 0}}, {{23.5f, 0}}, design, park});
    check(constrained.cost > 48, "Passed through protected area");
    const Disc fence[]{{{0, 0}, 29}};
    check(route(flat, {{{-26, -24}}, {{26, 24}}, design, fence}).failure == Failure::exhausted,
          "Crossed blocked district");
    check(turn_cost({4, 0}, {4, 0}, design) == 0 && turn_cost({0, 4}, {4, 0}, design) == blocked &&
              turn_cost({12, 4}, {12, 0}, design) > 0,
          "Approach heading must change feasibility and cost");
    auto junction = east;
    junction.from.arms = {Vector2{1, 0}, Vector2{-1, 0}};
    check(compare(flat, junction).cost > 32, "Acute departure from junction");
}
