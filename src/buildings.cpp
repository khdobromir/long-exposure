#include "building_mesh.hpp"
#include "exploration.hpp"

namespace buildings {
namespace {
using parcels::Site;
using parcels::Use;
using roads::Id;
constexpr Color ivory{242, 232, 207, 255}, chalk{231, 232, 225, 255}, stone{189, 186, 174, 255},
    clay{191, 138, 88, 255}, shell{222, 197, 158, 255}, mist{157, 177, 185, 255}, timber{120, 84, 66, 255},
    ink{61, 65, 75, 255}, blue{56, 81, 106, 255}, slate{88, 97, 108, 255}, rust{150, 75, 57, 255},
    pine{70, 104, 97, 255};

Building design(const Site& s, roads::Class street, terrain::Seed seed, const Building* neighbor) {
    Building b{};
    b.site = s.id;
    b.seed = seed;
    const auto pick = [&](unsigned channel) { return b.variation(channel); };
    const bool corner = s.secondary != roads::missing;
    const bool avenue = street == roads::Class::tram || street == roads::Class::collector;
    const auto a = s.local(s.footprint[0]), c = s.local(s.footprint[2]);
    const bool broad = c.x - a.x > 6.5f && c.y - a.y > 6;
    const float age =
        streets::variation(seed + 31, {std::floor(s.origin.x / 55), std::floor(s.origin.y / 55)});
    const float style = pick(1) + .34f * (age - .5f);
    if (s.use == Use::mixed && broad && (avenue || corner || style > .5f))
        b.family = Family::apartment;
    else if (s.use == Use::shop || s.use == Use::mixed)
        b.family = style < (corner ? .19f : avenue ? .48f : .72f) ? Family::shop : Family::commercial;
    else if (s.landing || (s.use == Use::hillside && style > .28f && style < .86f))
        b.family = Family::hillside;
    else
        b.family = style < .5f ? Family::old_house : Family::detached;

    const bool old = b.family == Family::old_house || b.family == Family::shop;
    const bool hill = b.family == Family::hillside;
    const float h = pick(2);
    switch (b.family) {
    case Family::old_house:
        b.floors = h < .28f ? 1 : 2;
        break;
    case Family::detached:
        b.floors = h < .09f ? 1 : 2;
        break;
    case Family::hillside:
        b.floors = h < .30f ? 1 : (h > .89f && !s.landing && s.level < 35 ? 3 : 2);
        break;
    case Family::shop:
        b.floors = h < .81f ? 2 : 3;
        break;
    case Family::commercial:
        b.floors = 2 + (h > .25f) + (h > .69f) + (avenue && h > .93f);
        if (corner) b.floors = std::min(5, b.floors + 1);
        if (neighbor && neighbor->floors == b.floors) b.floors += b.floors < 4 ? 1 : -1;
        break;
    case Family::apartment:
        b.floors = 3 + (h > .2f) + (h > .65f) + (avenue && h > .87f);
        break;
    }
    b.floor = (old ? 2.72f : 2.86f) + pick(3) * (b.business() ? .44f : .29f);
    b.first = b.business() ? 3.34f + .68f * pick(4) : b.floor;
    const float r = pick(5);
    if (b.family == Family::shop)
        b.roof = r < .57f ? Roof::gable : Roof::flat;
    else if (b.business())
        b.roof = Roof::flat;
    else if (old)
        b.roof = r < .58f ? Roof::gable : Roof::hip;
    else if (hill)
        b.roof = r < .50f                ? Roof::gable
                 : r < .76f || s.landing ? Roof::hip
                 : r < .93f              ? Roof::shed
                                         : Roof::flat;
    else
        b.roof = r < .32f ? Roof::flat : r < .74f ? Roof::shed : Roof::gable;

    // Retain a disc-width passage along exposed retaining edges.
    const float edge = s.peak > .16f ? 1.01f : .59f;
    const float half = std::min({-a.x, c.x, s.width / 2 - edge});
    b.base = {-half, a.y, half, std::min(c.y, s.depth - std::abs(s.skew) - edge)};
    b.upper = b.base;
    if (b.floors > 1) {
        const float space = std::min(1.65f, .24f * b.base.depth());
        if (pick(6) < (old ? .18f : hill ? .38f : .58f)) {
            b.upper.front += space * (.64f + .36f * pick(7));
            if (b.base.width() > 4.2f && pick(8) < .65f) {
                if (s.side > 0)
                    b.upper.left += .95f;
                else
                    b.upper.right -= .95f;
            }
        } else if (!old && pick(9) < .58f)
            b.base.front += .74f * space;
    }
    b.across = b.upper.width() > b.upper.depth();
    if (b.roof == Roof::gable && pick(10) < .28f && std::max(b.upper.width(), b.upper.depth()) < 7)
        b.across = !b.across;
    if (b.roof == Roof::flat) {
        b.rise = .39f + .42f * pick(11);
        if (b.family == Family::apartment ||
            (b.floors >= 4 && b.upper.width() > 4 && b.upper.depth() > 3.8f && pick(12) < .5f)) {
            const float x = b.upper.right - .65f, z = b.upper.back - .55f;
            b.access = {x - 2.25f, z - 2.64f, x, z};
        }
    } else {
        const float room = std::min({s.width / 2 - std::max(-b.upper.left, b.upper.right),
                                     s.depth - std::abs(s.skew) - b.upper.back, b.upper.front}) -
                           .39f;
        b.eave = std::min(room, (old ? .60f : hill ? .49f : .34f) + .14f * pick(13));
        const float span = b.across ? b.cover().depth() : b.cover().width();
        const float pitch = b.roof == Roof::shed ? .18f : b.business() ? .32f : .42f;
        b.rise = .16f + std::min(2.6f, span * (pitch + .15f * pick(14)) * (b.roof == Roof::shed ? 1.f : .5f));
    }
    if (!b.skirt() && b.base.front <= b.upper.front && (old || b.business() || pick(15) < .62f)) {
        const float width = old || b.business() ? half - .09f : 1.04f;
        const float center = old || b.business() ? 0.f : s.gate.x;
        b.canopy = {std::max(-half, center - width),
                    std::max(s.gate.run + .22f, b.base.front - (old ? 1.06f : .78f)),
                    std::min(half, center + width), b.base.front};
    }

    const float paint = pick(20), accent = pick(21);
    b.plaster = old ? (paint < .34f   ? ivory
                       : paint < .64f ? shell
                       : paint < .85f ? stone
                                      : clay)
                    : (paint < .39f   ? chalk
                       : paint < .64f ? ivory
                       : paint < .85f ? stone
                                      : mist);
    b.siding = old || (hill && age > .6f) ? (accent < .58f   ? timber
                                             : accent < .76f ? clay
                                                             : b.plaster)
               : accent < .34f            ? (age > .6f ? slate : stone)
                                          : b.plaster;
    b.cap = b.roof == Roof::flat ? (paint < .56f ? stone : slate)
            : pick(22) < .055f   ? rust
            : pick(22) < .1f     ? pine
            : accent < .38f      ? ink
            : accent < .67f      ? blue
                                 : slate;
    return b;
}

// Look across the gap at three points on each wall. A lower neighbour
// can shelter the base while leaving an upper opening towards the channel.
void surroundings(Building& b, const Site& s, const parcels::Plan& plan, const Layout& layout) {
    if (b.view_gap) return;
    const auto corners = b.base.corners(s);
    for (Id i = 1; i < 4; ++i) {
        const auto a = corners[i], edge = corners[(i + 1) % 4] - a;
        const auto outward = Vector2Normalize(Vector2{edge.y, -edge.x});
        for (float t : {.22f, .5f, .78f}) {
            const auto p = a + edge * t + outward * 2.8f;
            for (auto j : plan.near(p)) {
                const auto& other = layout.lots[j];
                if (other.site == b.site || other.view_gap) continue;
                const auto& site = plan.sites[j];
                const auto local = site.local(p);
                const auto q = other.base.expand(.4f);
                if (local.x > q.left && local.x < q.right && local.y > q.front && local.y < q.back &&
                    site.level + other.deck() > s.level + 1)
                    b.sheltered[i] = true;
            }
        }
    }

    if (b.floors < 2 || b.business() || b.skirt()) return;
    const float setback = b.upper.front - b.base.front;
    const float depth = std::min(1.13f, b.upper.front - std::max(s.gate.run + .38f, .48f));
    if (depth < .68f || (b.canopy.width() > 0 && b.first - .14f < b.lintel() + .32f)) return;
    const float chance = setback > .7f ? .86f : b.family == Family::hillside ? .57f : .38f;
    if (b.variation(32) > chance) return;
    const float width = std::min(b.upper.width() - .22f, 2.65f + 1.62f * b.variation(33));
    const float left = b.variation(34) > .5f ? b.upper.left + .11f : b.upper.right - .11f - width;
    b.balcony = {left, b.upper.front - depth, left + width, b.upper.front};
}

// Clip the direction to the oriented solid, including its vertical range.
bool blocks(const Building& b, Vector2 start, Vector2 end, float y, float target) {
    bool hit = false;
    b.solids(
        [&](Rect q, float low, float high) {
            float first = 0, last = 1;
            const auto clip = [&](float a, float d, float l, float r) {
                if (std::abs(d) < 1e-6f) return a >= l && a <= r;
                const float p = (l - a) / d, t = (r - a) / d;
                first = std::max(first, std::min(p, t));
                last = std::min(last, std::max(p, t));
                return first <= last;
            };
            hit |= clip(start.x, end.x - start.x, q.left, q.right) &&
                   clip(start.y, end.y - start.y, q.front, q.back) && clip(y, target - y, low, high);
        },
        false);
    return hit;
}

Building adjust(const Site& s, const Building& original, auto obstructs) {
    if (original.family == Family::apartment) return original;
    for (int option = 0; option < 4; option++) {
        auto b = original;
        const float side = std::clamp(std::min(b.base.width(), b.upper.width()) - 3.1f, 0.f, 1.12f);
        const float back = std::clamp(std::min(b.base.depth(), b.upper.depth()) - 3.5f, 0.f, 1.65f);
        if (option == 0) {
            b.base.back -= back;
            b.upper.back -= back;
        } else if (option == 1) {
            b.base.left += side;
            b.upper.left += side;
        } else if (option == 2) {
            b.base.right -= side;
            b.upper.right -= side;
        } else if (b.floors > (b.business() ? 2 : 1)) {
            --b.floors;
            b.access = {};
            if (b.floors == 1) {
                b.upper = b.base;
                b.eave = std::min(b.eave, s.width / 2 - std::max(-b.base.left, b.base.right) - .39f);
            }
        }
        if (s.gate.x < b.base.left + .7f || s.gate.x > b.base.right - .7f) continue;
        if (b.access.width() > 0) {
            const float dx = b.upper.right - original.upper.right, dz = b.upper.back - original.upper.back;
            b.access = {b.access.left + dx, b.access.front + dz, b.access.right + dx, b.access.back + dz};
        }
        if (b.canopy.width() > 0) {
            b.canopy.left = std::max(b.canopy.left, b.base.left);
            b.canopy.right = std::min(b.canopy.right, b.base.right);
        }
        if (b.roof == Roof::hip) b.across = b.upper.width() > b.upper.depth();
        if (!obstructs(b)) return b;
    }
    return original;
}

struct Change {
    Id index;
    Building alternative;
};

// Keep a few clear directions. Prefer losing a floor to losing a frontage.
int frame(Layout& layout, const terrain::Field& field, Vector2 origin, int budget) {
    const auto& sites = field.development()->sites;
    const float eye = field.ground(origin.x, origin.y) + tuning::eye;
    const float plain = terrain::coast.plain;
    int clear = 0;
    for (int k = 0; k <= 40; k++) {
        const Vector2 target{10.f * static_cast<float>((k % 2 ? 1 : -1) * ((k + 1) / 2)), -165};
        bool visible = true;
        for (int j = 1; j < 500; j++) {
            const float t = static_cast<float>(j) / 500;
            const auto p = Vector2Lerp(origin, target, t);
            if (field.ground(p.x, p.y) > std::lerp(eye, plain, t)) {
                visible = false;
                break;
            }
        }
        if (!visible) continue;
        int cost = 0;
        std::vector<Change> changes;
        for (Id i = 0; i < sites.size(); ++i) {
            const auto& s = sites[i];
            auto b = layout.lots[i];
            const auto a = s.local(origin), z = s.local(target);
            const auto obstructs = [&](const Building& test) {
                return blocks(test, a, z, eye - s.level, plain - s.level);
            };
            if (!obstructs(b)) continue;
            if (!budget) {
                cost = 1;
                break;
            }
            b = adjust(s, b, obstructs);
            if (obstructs(b)) {
                if (s.landing || s.secondary != roads::missing || s.origin.y < -155 ||
                    b.family == Family::apartment) {
                    cost = budget + 1;
                    break;
                }
                b.view_gap = true;
                cost += 3;
            } else
                ++cost;
            if (cost > budget) break;
            changes.push_back({i, b});
        }
        if (cost > budget) continue;
        ++clear;
        for (const auto& change : changes) {
            layout.lots[change.index] = change.alternative;
            layout.gaps += change.alternative.view_gap;
        }
        budget -= cost;
    }
    return clear;
}
} // namespace

Layout compose(const terrain::Field& field, const streets::District& district, terrain::Seed seed) {
    const auto& sites = field.development()->sites;
    Layout result;
    result.lots.reserve(sites.size());
    for (Id i = 0; i < sites.size(); ++i) {
        const auto& s = sites[i];
        const bool adjacent = i && sites[i - 1].edge == s.edge && s.side == sites[i - 1].side &&
                              s.station - sites[i - 1].station < 18;
        result.lots.push_back(
            design(s, district.graph.edges[s.edge].kind, seed, adjacent ? &result.lots.back() : nullptr));
    }
    const auto& lookout = terrain::coast.terraces.front();
    const auto rim = lookout.center - Vector2{0, lookout.radius};
    frame(result, field, lookout.center, 4);
    if (!district.stairs.empty()) {
        const auto& stair = *std::ranges::max_element(district.stairs, {}, &streets::Stairway::run);
        frame(result, field, stair.at(stair.run() + 1), 6);
        frame(result, field, stair.at(stair.run() * .45f), 5);
    }
    const auto& nodes = district.graph.nodes;
    const auto junction = std::ranges::min_element(nodes, {}, [&](const roads::Node& node) {
        return node.incident.size() < 3 ? roads::blocked
                                        : Vector2Distance(node.site.xz, rim) +
                                              6 * std::abs(node.site.height - .72f * lookout.elevation);
    });
    if (junction != nodes.end() && junction->incident.size() >= 3) frame(result, field, junction->site.xz, 4);
    frame(result, field, rim, 10);
    result.rim_openings = frame(result, field, rim, 0);
    // Fill part of an existing overhang only after the skyline trials.
    // Moving a door must not change which neighbouring roof loses a floor.
    for (Id i = 0; i < sites.size(); ++i) {
        const auto& s = sites[i];
        auto& b = result.lots[i];
        if (b.view_gap || b.base.front <= b.upper.front) continue;
        const auto kind = district.graph.edges[s.edge].kind;
        const bool row = b.family == Family::commercial &&
                         (kind == roads::Class::tram || s.secondary != roads::missing);
        const bool hillside = b.family == Family::hillside && streets::pedestrian(kind);
        if (row || hillside)
            b.base.front = std::lerp(b.upper.front, b.base.front, .12f + .23f * b.variation(89));
    }
    for (Id i = 0; i < sites.size(); ++i)
        surroundings(result.lots[i], sites[i], *field.development(), result);
    enclose(result, field, district, seed);
    connect_streets(result, field, district, seed);
    line_passages(result, field, district);
    return result;
}
} // namespace buildings
