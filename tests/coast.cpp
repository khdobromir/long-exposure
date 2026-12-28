#include "coast_checks.hpp"
#include "buildings.hpp"
#include "exploration.hpp"
#include "options.hpp"
#include "region.hpp"

#include <cstdlib>
#include <iostream>

namespace {
void check(bool valid, const char* message) {
    if (!valid) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}
} // namespace

int main() {
    const char* coast[]{"--coast", "--seed", "42"};
    const char* mixed[]{"--coast", "--buildings"};
    const auto selected = parse_options(coast);
    check(selected && selected->scene == parse_options({})->scene && !parse_options(mixed),
          "Select coast by default or explicitly, never alongside another scene");
    const auto raw = terrain::generate(42);
    const auto net = roads::generate(raw);
    const auto district = streets::grow(raw, net.graph, 42);
    auto surface = roads::integrate(raw, district.graph, terrain::coast, {}, district.stairs);
    auto& field = surface.field;
    field.develop(parcels::develop(field, district, 42));
    field.build(district, 42);
    check(field.development()->sites.size() == 273 && field.architecture()->gaps == 5,
          "Protected district changed");
    check(field.development()->near({-195, -400}).empty() &&
              field.development()->near({1e30f, -1e30f}).empty(),
          "Outside queries returned edge lots");
    field.show_coast(true);
    const auto region = coast::generate(field, 42);
    check(!region.land.empty() && !region.port.surface.indices.empty() && !region.water.indices.empty(),
          "Missing land, quay or water");
    survey::CoastAudit audit;
    audit.check(field, region);
    std::cout << "seams " << audit.seams << " invalid " << audit.invalid << " blocked " << audit.blocked
              << " flooded " << audit.flooded << " port grade " << audit.port_grade << "\n";
    check(audit.good(), "Regional surface or harbor cut");
    check(region.lookout.y < 116 && field.ground(region.lookout.x, region.lookout.y) > 43 &&
              Vector2Distance(region.lookout, terrain::coast.terraces.front().center) < 26,
          "Downhill lookout");
    const auto again = coast::generate(field, 42);
    const auto other = coast::generate(field, 43);
    check(region.land.size() == again.land.size() &&
              region.land.back().positions != other.land.back().positions,
          "Regional variation");
    for (std::size_t i = 0; i < region.land.size(); i++) {
        const auto& a = region.land[i];
        const auto& b = again.land[i];
        check(a.positions == b.positions && a.normals == b.normals && a.indices == b.indices,
              "Unstable ring");
    }
    check(region.approaches.y - region.approaches.x > 60, "Separated approaches");
    Observer along(field, {{90, 0, -240}});
    for (int i = 0; i < 25; i++) {
        const auto previous = along.view().position;
        along.update({.right = true, .fast = true}, .1f, true, {}, &field);
        const auto current = along.view().position;
        check(Vector3Distance(previous, current) <= .401f && current.z >= coast::quay(current.x) + .62f,
              "Oblique coping accelerated the observer or let the disc cross");
    }
    check(along.view().position.z > -230, "Failed to slide along the angled wall");
    // A fast approach on the inclined harbor return used to reach
    // the coping during braking and deflect the return walk on seed 23.
    Observer turn(field, {{95.5f, 0, -201}});
    for (int i = 0; i < 200 && turn.view().position.z > coast::quay(95.5f) + 2.5f; i++)
        turn.update({.forward = true, .fast = true}, .1f, true, {}, &field);
    turn.update({.back = true, .fast = true}, .1f, true, {}, &field);
    check(turn.view().position.x == 95.5f, "Leave room to brake on the promenade");
    Observer walker(field, {{0, 0, -199}});
    for (int i = 0; i < 80; i++) walker.update({.forward = true, .fast = true}, .1f, true, {}, &field);
    const auto saved = walker.view().position;
    check(saved.z < -206 && saved.y == 3.65f, "Walk beyond the old boundary to dry quay contact");
    walker.update({.toggle = true}, 0, true, {}, &field);
    for (int i = 0; i < 90; i++)
        walker.update({.forward = true, .down = true, .fast = true}, .1f, true, {}, &field);
    check(walker.view().position.z < -300 && walker.view().position.y == tuning::radius, "Fly above water");
    const auto flight = walker.view().position;
    walker.resettle(raw);
    check(raw.grid().contains(walker.view().position.x, walker.view().position.z), "Comparison clamp");
    walker.resettle(field);
    check(walker.view().position == flight, "Comparison lost the coastal view");
    walker.update({.toggle = true}, .1f, true, {}, &field);
    walker.update({}, .1f, true, {}, &field);
    check(!walker.aerial() && walker.view().position == saved, "Restore waterfront pose");
}
