#include "building_checks.hpp"

#include <cstdlib>
#include <iostream>

namespace {
using buildings::Finish;
static_assert(sizeof(Finish) == 1 && static_cast<int>(Finish::wall) == 2 &&
              static_cast<int>(Finish::glass) == 9 && static_cast<int>(Finish::lattice) == 12 &&
              static_cast<int>(Finish::banner) == 32 && static_cast<int>(Finish::masonry) == 33 &&
              static_cast<int>(Finish::reflector) == 37 && static_cast<int>(Finish::sleeve) == 38);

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
void passages(const terrain::Field& field, const roads::Graph& graph) {
    // Follow every shortcut in both directions. The new garden edges
    // should enclose parts of the walk while keeping the shoulders usable.
    int enclosed = 0;
    for (const auto& edge : graph.edges) {
        if (edge.kind != roads::Class::passage) continue;
        const auto start = edge.line.front().xz, end = edge.line.back().xz;
        const auto axis = Vector2Normalize(end - start);
        const auto normal = Vector2{-axis.y, axis.x};
        const auto distance = Vector2Distance(start, end);
        for (const auto& wall : field.architecture()->boundaries) {
            const auto delta = (wall.a + wall.b) * .5f - start;
            const auto station = Vector2DotProduct(delta, axis);
            if (station < 3 || station > distance - 3) continue;
            const float gap = std::abs(Vector2DotProduct(delta, normal)) - wall.half;
            check(gap >= edge.design.width / 2, "boundary inside passage");
            if (gap < edge.design.width / 2 + .25f) ++enclosed;
        }
        const float yaw = std::atan2(axis.x, -axis.y) * RAD2DEG;
        for (float side : {-.5f, .5f}) {
            const auto p = start + normal * side;
            Observer observer(field, {{p.x, 0, p.y}, yaw});
            for (bool out : {true, false}) {
                for (int i = 1; .1f * tuning::precision * static_cast<float>(i) <= distance; ++i)
                    observer.update({.forward = out, .back = !out, .precise = true}, .1f, true, {}, &field);
                const auto eye = observer.view().position;
                const auto target = (out ? end : start) + normal * side;
                check(Vector2Distance({eye.x, eye.z}, target) < .06f, "open two-way passage");
            }
        }
    }
    check(enclosed > 0, "missing garden edges");

    // Include shallow gate fittings in a mesh check against the sliding disc.
    for (const auto& wall : field.architecture()->boundaries) {
        if (!wall.mailbox) continue;
        buildings::Layout sample;
        sample.boundaries.push_back(wall);
        const auto parts = buildings::build_boundaries(sample);
        const auto& xyz = parts.front().surface.positions;
        const auto axis = Vector2Normalize(wall.b - wall.a);
        for (std::size_t i = 0; i < xyz.size(); i += 3) {
            const auto d = Vector2{xyz[i], xyz[i + 2]} - wall.a;
            check(std::abs(d.x * axis.y - d.y * axis.x) < wall.half + tuning::radius &&
                      xyz[i + 1] <= wall.low + wall.height + .001f,
                  "gate fittings exceed boundary clearance");
        }
    }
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

void utilities(terrain::Field& field, const buildings::Layout& repeat) {
    using namespace infrastructure;
    const auto& town = *field.architecture();
    const auto& net = town.utilities;
    const auto& posts = net.supports;
    check(posts == repeat.utilities.supports && net.spans == repeat.utilities.spans &&
              net.bins == repeat.utilities.bins,
          "repeat network");
    const auto& plan = *field.development();
    std::array<float, 2> last{-200, -200};
    int services = 0;
    for (const auto& wire : net.spans) {
        const auto& a = posts.at(wire.from);
        check(wire.segments > 0 && wire.sag > 0 && wire.radius > 0 &&
                  wire.point(.5f).y < (wire.a.y + wire.b.y) / 2,
              "cable profile");
        if (wire.line == Line::service) {
            const auto& s = plan.sites.at(wire.to);
            const auto& b = town.lots[wire.to];
            const auto p = s.local({wire.b.x, wire.b.z});
            check(!b.view_gap && p.x > b.upper.left && p.x < b.upper.right &&
                      std::abs(p.y - b.upper.front + .26f) < .001f && wire.b.y > s.level + b.first &&
                      wire.b.y < s.level + b.deck(),
                  "service bracket on the upper frontage");
            ++services;
        } else {
            const auto& b = posts.at(wire.to);
            if (wire.line == Line::contact) {
                auto& end = last[wire.a.z > -172 ? 1u : 0u];
                check(a.kind == Kind::mast && b.kind == Kind::mast && std::abs(wire.a.x - end) <= (end == -200 ? 1.f : .001f) &&
                          wire.b.x > wire.a.x && wire.a.z == wire.b.z &&
                          std::abs(std::abs(wire.a.z + 172) - 1.62f) < .001f && wire.a.x == a.base.x &&
                          wire.b.x == b.base.x && wire.a.y == a.ground + contact_height &&
                          wire.b.y == b.ground + contact_height,
                      "continuous contact over each track");
                end = wire.b.x;
            } else {
                check(Vector2Distance({wire.a.x, wire.a.z}, a.base) < 1.3f &&
                          Vector2Distance({wire.b.x, wire.b.z}, b.base) < 1.3f,
                      "span ends on fittings");
            }
        }
        auto start = wire.a;
        for (int i = 1; i <= wire.segments; ++i) {
            const auto end = wire.point(static_cast<float>(i) / static_cast<float>(wire.segments));
            const int steps = static_cast<int>(std::ceil(Vector3Distance(start, end) / .20f));
            for (int j = 0; j <= steps; ++j) {
                const auto p = Vector3Lerp(start, end, static_cast<float>(j) / static_cast<float>(steps));
                check(p.y - field.ground(p.x, p.z) >= (wire.line == Line::contact ? 5.49f : 3.3f),
                      "clearance along rendered cable segments");
            }
            start = end;
        }
    }
    check(services > 0 && std::ranges::min(last) > 198, "connected houses and tram portals");
    for (Id i = 0; i < posts.size(); ++i) {
        const auto& s = posts[i];
        const auto& ids = net.bins[static_cast<Id>(plan.bin(s.base))];
        check(std::ranges::count(ids, i) == 1 && s.radius > 0 &&
                  std::abs(field.sample(s.base.x, s.base.y).height - s.ground) < .001f &&
                  (s.kind != Kind::pole || s.links > 0),
              "grounded indexed supports");
        for (Id j = 0; j < i; ++j)
            check(Vector2Distance(s.base, posts[j].base) >= 2.99f, "distinct supports");
    }

    const auto post = std::ranges::find(posts, Kind::pole, &Support::kind);
    check(post != posts.end(), "residential poles");
    const auto& s = *post;
    const auto reach = s.radius + tuning::radius;
    const auto pos = [](const Observer& o) {
        const auto p = o.view().position;
        return Vector2{p.x, p.z};
    };
    for (float turn : {-30.f, 0.f, 30.f}) {
        const float yaw = std::atan2(-s.facing.x, s.facing.y) * RAD2DEG + turn;
        const auto start = s.base + Vector2{-std::sin(yaw * DEG2RAD), std::cos(yaw * DEG2RAD)} * 1.5f;
        Observer walker(field, {{start.x, 0, start.y}, yaw});
        for (int i = 0; i < 5; ++i)
            walker.update({.forward = true, .fast = true}, .1f, true, {}, &field);
        check(std::abs(Vector2Distance(pos(walker), s.base) - reach) < .002f, "pole collision");
        const auto contact = pos(walker);
        walker.update({.toggle = true}, .1f, true, {}, &field);
        walker.update({.forward = true}, .05f, true, {}, &field);
        check(Vector2Distance(contact, pos(walker)) < .003f, "low flight pole collision");
        walker.update({.toggle = true}, .1f, true, {}, &field);
        for (int i = 0; i < 4; i++)
            walker.update({}, .1f, true, {}, &field);
        check(!walker.aerial() && Vector2Distance(contact, pos(walker)) < .001f, "return at pole");
        for (int i = 0; i < 6; ++i)
            walker.update({.forward = true, .right = true}, .1f, true, {}, &field);
        check(Vector2Distance(contact, pos(walker)) > .55f &&
                  Vector2Distance(pos(walker), s.base) >= reach - .001f,
              "slide past round pole");
    }
    field.show_buildings(false);
    Observer camera(field, {{s.base.x, 0, s.base.y}});
    camera.update({.toggle = true}, 0, true, {}, &field);
    field.show_buildings(true);
    camera.resettle(field);
    check(camera.view().position.y >= s.ground + s.height + tuning::radius - .001f, "restore occupied pole");
    camera.update({.toggle = true}, .1f, true, {}, &field);
    for (int i = 0; i < 4; i++)
        camera.update({}, .1f, true, {}, &field);
    check(!camera.aerial() && Vector2Distance(pos(camera), s.base) >= reach - .001f, "recover saved pose");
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
    utilities(field, repeat);
    passages(field, district.graph);
    survey::BuildingAudit audit;
    bool moved = false, lifted = false;
    std::array<int, 4> roofs{};
    std::array<int, 6> families{};
    auto original = buildings::build_boundaries(layout);
    auto again = buildings::build_boundaries(repeat);
    check(!original.empty() && layout.bins == repeat.bins, "repeat boundary ownership");
    for (roads::Id i = 0; i < layout.boundaries.size(); ++i) {
        const auto& w = layout.boundaries[i];
        const auto ids = layout.nearby_boundaries(*field.development(), (w.a + w.b) * .5f);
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
        for (auto id : layout.nearby_boundaries(*field.development(), site.at(0, -site.clearance + width / 2))) {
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
