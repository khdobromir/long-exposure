#include "building_checks.hpp"

#include <cstdlib>
#include <iostream>

namespace {
using buildings::Finish;
static_assert(sizeof(Finish) == 1 && static_cast<int>(Finish::wall) == 2 &&
              static_cast<int>(Finish::glass) == 9 && static_cast<int>(Finish::lattice) == 12 &&
              static_cast<int>(Finish::banner) == 32 && static_cast<int>(Finish::masonry) == 33);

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
void stairs(terrain::Field& field, const streets::Stairway& stair) {
    auto p = stair.at(-1);
    const auto yaw = std::atan2(stair.axis.x, -stair.axis.y) * RAD2DEG;
    Observer walker(field, {{p.x, 0, p.y}, yaw});
    const auto position = [&] {
        const auto eye = walker.view().position;
        return Vector2{eye.x, eye.z};
    };
    for (bool up : {true, false}) {
        for (int i = 1; .1f * tuning::precision * static_cast<float>(i) <= stair.run() + 2; ++i)
            walker.update({.forward = up, .back = !up, .precise = true}, .1f, true, {}, &field);
        check(Vector2Distance(position(), up ? stair.at(stair.run() + 1) : p) < .05f, "open stair run");
    }

    p = stair.at(stair.begin(0) + 1);
    walker = Observer(field, {{p.x, 0, p.y}, yaw});
    const auto lateral = Vector2{-stair.axis.y, stair.axis.x};
    const float limit = stair.width / 2 - tuning::radius;
    for (int i = 0; i < 7; ++i)
        walker.update({.forward = true, .right = true}, .1f, true, {}, &field);
    check(std::abs(Vector2DotProduct(position() - p, lateral) - limit) < .02f &&
              Vector2DotProduct(position() - p, stair.axis) > .84f, "slide along stair guard");
    p = position();
    walker.update({.toggle = true}, .1f, true, {}, &field);
    for (int i = 0; i < 6; ++i) walker.update({.down = true}, .1f, true, {}, &field);
    for (int i = 0; i < 4; ++i) walker.update({.right = true}, .05f, true, {}, &field);
    check(Vector2Distance(p, position()) < .02f, "low flight meets guard");
    field.show_buildings(false);
    walker.update({.right = true}, .09f, true, {}, &field);
    check(Vector2Distance(p, position()) > .15f, "hidden guard releases flight");
    field.show_buildings(true);
    walker.resettle(field);
    check(walker.view().position.y > field.ground(position().x, position().y) + .4f, "restored guard lifts flight");
    walker.update({.toggle = true}, .1f, true, {}, &field);
    walker.update({}, .1f, true, {}, &field);
    check(!walker.aerial() && Vector2Distance(position(), p) < .001f, "return beside guard");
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
    auto original = buildings::build_boundaries(layout);
    auto again = buildings::build_boundaries(repeat);
    check(!original.empty() && layout.bins == repeat.bins, "repeat boundary ownership");
    for (roads::Id i = 0; i < layout.boundaries.size(); ++i) {
        const auto& w = layout.boundaries[i];
        const auto ids = layout.near(*field.development(), (w.a + w.b) * .5f);
        check(std::ranges::count(ids, i) == 1, "indexed boundary");
        for (auto j : ids) {
            if (j >= i) continue;
            const auto& other = layout.boundaries[j];
            check(!((w.a == other.a && w.b == other.b) || (w.a == other.b && w.b == other.a)),
                  "one owner per divider");
        }
    }
    int joints = 0;
    for (const auto& site : sites) {
        if (!site.landing) continue;
        const float width = district.graph.edges[site.edge].design.width;
        for (auto id : layout.near(*field.development(), site.at(0, -site.clearance + width / 2))) {
            const auto& wall = layout.boundaries[id];
            if (wall.finish != Finish::masonry || wall.half != .087f) continue;
            const auto end = site.local(wall.b);
            if (std::abs(end.y - parcels::Site::strip) > .001f || std::abs(end.x) > 1) continue;
            const auto start = site.local(wall.a);
            check(std::abs(start.y + site.clearance - width / 2 - .215f) < .001f &&
                      std::abs(start.x - site.gate.x) - wall.half >= site.gate.width / 2,
                  "landing return meets the outside of the guard and clears the gate");
            ++joints;
        }
    }
    check(joints > 0, "sample landing returns");
    stairs(field, *std::ranges::max_element(district.stairs, {}, &streets::Stairway::run));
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
