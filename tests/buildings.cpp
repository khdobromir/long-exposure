#include "building_checks.hpp"

#include <cstdlib>
#include <iostream>

namespace {
using buildings::Finish;
static_assert(sizeof(Finish) == 1 && static_cast<int>(Finish::wall) == 2 &&
              static_cast<int>(Finish::glass) == 9 && static_cast<int>(Finish::lattice) == 12 &&
              static_cast<int>(Finish::banner) == 32);

void check(bool valid, const char* message) {
    if (!valid) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}
void motion(terrain::Field& field, const parcels::Site& s, const buildings::Building& b) {
    const auto q = b.base;
    const float z = q.front - tuning::radius;
    const auto entry = s.at(s.gate.x, z);
    const auto yaw = std::atan2(s.inward.x, -s.inward.y) * RAD2DEG;
    const auto position = [&](const Observer& o) {
        const auto p = o.view().position;
        return s.local({p.x, p.z});
    };
    Observer walk(field, {{entry.x, 0, entry.y}, yaw});
    for (int i = 0; i < 5; i++)
        walk.update({.forward = true, .left = true, .fast = true}, .1f, true, {}, &field);
    auto p = position(walk);
    check(p.x > s.gate.x + .8f && std::abs(p.y - z) < .001f, "oblique slide");
    for (int i = 0; i < 12; i++) walk.update({.left = true}, .1f, true, {}, &field);
    for (int i = 0; i < 6; i++) walk.update({.forward = true}, .1f, true, {}, &field);
    p = position(walk);
    check(p.x >= q.right + tuning::radius - .001f && p.y > q.front + .3f, "corner passage");

    const float center = (q.front + q.back) / 2;
    const auto inside = s.at(0, center);
    field.show_buildings(false);
    Observer camera(field, {{inside.x, 0, inside.y}, yaw, 0, 42});
    camera.update({.toggle = true}, 0, true, {}, &field);
    field.show_buildings(true);
    camera.resettle(field);
    check(camera.view().position.y >= s.level + b.deck() + b.rise + tuning::radius - .001f, "restore flight");
    for (int i = 0; i < 10; i++) camera.update({.down = true, .fast = true}, .1f, true, {}, &field);
    check(camera.view().position.y >= s.level + b.deck() + b.rise + tuning::radius - .001f, "roof contact");
    camera.update({.toggle = true}, .1f, true, {}, &field);
    for (int i = 0; i < 4; i++) camera.update({}, .1f, true, {}, &field);
    p = position(camera);
    check(!camera.aerial() && camera.view().fov == 42 &&
              (p.x <= q.left - .299f || p.x >= q.right + .299f || p.y <= z + .001f || p.y >= q.back + .299f),
          "restore walking pose");
}
} // namespace

int main() {
    auto raw = terrain::generate(42);
    auto net = roads::generate(raw);
    auto district = streets::grow(raw, net.graph, 42);
    auto surface = roads::integrate(raw, district.graph, terrain::coast, {}, district.stairs);
    auto& field = surface.field;
    field.develop(parcels::develop(field, district, 42));
    field.build(district, 42);
    const auto& layout = *field.architecture();
    const auto repeat = buildings::compose(field, district, 42);
    const auto& sites = field.development()->sites;
    check(layout.lots.size() == sites.size() && layout.lots.size() == repeat.lots.size() &&
              sites.size() == 273 && layout.gaps == 5,
          "building count");
    survey::BuildingAudit audit;
    bool moved = false, lifted = false;
    std::array<int, 4> roofs{};
    std::array<int, 6> families{};
    std::vector<buildings::Batch> original, again;
    for (roads::Id i = 0; i < sites.size(); ++i) {
        const auto& b = layout.lots[i];
        const auto& s = sites[i];
        audit.site(field, i);
        audit.triangles(s, b);
        if (!audit.good()) {
            std::cerr << "site " << s.id << " errors " << audit.invalid << ' ' << audit.unsupported << ' '
                      << audit.overlaps << ' ' << audit.circulation << ' ' << audit.inaccessible << '\n';
            return 1;
        }
        buildings::append(original, s, b);
        buildings::append(again, s, repeat.lots[i]);
        if (b.view_gap) continue;
        roofs[static_cast<unsigned>(b.roof)]++;
        families[static_cast<unsigned>(b.family)]++;
        if (!lifted && b.floors == 1 && b.canopy.width() > 0 && b.eave > .4f && b.canopy.depth() > .4f) {
            const auto start = s.at(s.gate.x, b.base.front - .35f);
            field.show_buildings(false);
            Observer flight(field, {{start.x, 0, start.y}});
            flight.update({.toggle = true}, .1f, true, {}, &field);
            flight.update({}, .1f, true, {}, &field);
            field.show_buildings(true);
            flight.resettle(field);
            check(flight.view().position.y >= s.level + b.height() + tuning::radius - .001f,
                  "restore flight through overlapping canopy and roof bounds");
            lifted = true;
        }
        if (!moved && std::abs(s.inward.x) > .3f && std::abs(s.inward.y) > .3f && s.width < 6 &&
            s.gate.x == 0 && b.base == b.upper && b.eave > .3f && s.peak > .16f) {
            motion(field, s, b);
            moved = true;
        }
    }
    check(original.size() == again.size() && moved && lifted, "collision and batch coverage");
    for (roads::Id i = 0; i < original.size(); i++) {
        const auto& m = original[i].surface;
        const auto& n = again[i].surface;
        check(m.positions.size() / 3 <= 65536 && m.positions == n.positions && m.indices == n.indices &&
                  m.normals == n.normals && original[i].uv == again[i].uv &&
                  std::ranges::equal(original[i].colors, again[i].colors, ColorIsEqual),
              "stable indexed geometry");
    }
    check(std::ranges::min(roofs) > 0 && std::ranges::min(families) > 0, "varied buildings");
}
