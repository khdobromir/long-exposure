#include "building_mesh.hpp"
#include "exploration.hpp"

namespace buildings {
namespace {
using parcels::Id;
using parcels::Site;
constexpr Color granite{122, 128, 132, 255}, sand{190, 185, 168, 255}, lime{228, 213, 182, 255},
    ash{156, 162, 162, 255}, cedar{128, 78, 49, 255}, iron{57, 68, 77, 255};

// Height of the sightline to the middle of the channel at a foreground point.
struct View {
    Vector2 origin;
    float eye;
    float water(Vector2 p) const {
        const float t = (origin.y - p.y) / (origin.y + 420);
        if (t <= 0 || std::abs(p.x - origin.x * (1 - t)) > 200 * t + 1) return roads::blocked;
        return eye * (1 - t);
    }
};

constexpr float guard_offset = .11f, guard_half = .105f;

struct Streetscape {
    const terrain::Field& field;
    const parcels::Plan& plan;
    Layout& layout;
    std::vector<View> views;

    void add(Boundary wall) const {
        const Vector2 margin{.55f, .55f};
        const auto lo = Vector2Min(wall.a, wall.b) - margin, hi = Vector2Max(wall.a, wall.b) + margin;
        plan.visit({lo, lo, hi, hi}, [&](Id bin) { layout.bins[bin].push_back(layout.boundaries.size()); });
        layout.boundaries.push_back(wall);
    }

    // Keep side passages open. The lower site ID owns a common divider.
    bool owns(const Site& s, Vector2 p) const {
        for (auto id : plan.near(p)) {
            const auto& other = plan.sites[id];
            if (other.id == s.id) continue;
            const auto q = other.local(p);
            if (q.y < Site::strip && q.y >= -other.clearance &&
                std::abs(q.x - other.gate.x) < other.gate.width / 2 + .55f)
                return false;
            if (other.id < s.id && std::abs(q.x) < other.width / 2 + 1.5f && q.y > -1 &&
                q.y < other.rear(q.x) + 1)
                return false;
        }
        return true;
    }

    void yard(const Site& s, Building& b, float width) const {
        if (b.view_gap) return;
        for (auto view : views) {
            // Omit an optional projection if it cuts the water band beside a stair.
            if (b.balcony.width() > 0) {
                for (auto p : b.balcony.corners(s)) {
                    const float y = view.water(p) - s.level;
                    if (y > b.first - .24f && y < b.first + 1.24f) b.balcony = {};
                }
            }
            const auto q = b.upper.corners(s);
            for (Id i : {0u, 1u}) {
                const auto p = q[3 - i];
                const float y = view.water(p) - s.level;
                if (y > 0 && y < b.deck()) b.flush_corner[i] = true;
            }
        }
        if (b.business()) return;
        const bool old = b.family == Family::old_house;
        const bool modern = b.family == Family::detached;
        const float edge = s.width / 2 - Site::strip;
        const auto front = Site::strip + .12f;
        const auto gate = s.gate;
        const bool framed = !s.vehicle && (s.landing || old || b.variation(71) < .64f);
        const float h = (s.landing ? .84f : modern ? .47f : .63f) + .43f * b.variation(72);
        for (int side : {-1, 1}) {
            const float sign = static_cast<float>(side);
            const auto salt = side > 0 ? 76u : 80u;
            const float opening = gate.x + sign * (gate.width / 2 + .05f);
            const float pier = framed ? .22f : 0;
            const float length = edge - .03f - sign * opening - pier;
            if (length < .32f || (!framed && b.variation(salt) < (s.vehicle ? .48f : .22f))) continue;
            const auto a = s.at(opening + sign * pier, front), corner = s.at(sign * (edge - .03f), front);
            const bool slats = b.variation(salt + 1) < (modern ? .64f : .26f);
            const auto finish = slats       ? Finish::screen
                                : old       ? Finish::rendered
                                : s.landing ? Finish::masonry
                                            : Finish::blockwork;
            const Color tint = slats ? (modern ? iron : cedar) : old ? lime : s.landing ? granite : sand;
            // A low water view across a drop calls for an open guard instead of a solid screen.
            float clearance = roads::blocked;
            for (auto view : views)
                for (auto p : {a, corner}) {
                    const float y = view.water(p) - s.level;
                    if (y > 0) clearance = std::min(clearance, y);
                }
            const bool guard = clearance < .85f && s.level - field.sample(corner.x, corner.y).height > .5f;
            if (!guard && clearance < .38f) continue;
            const float height = guard ? .94f : std::min(slats ? h + .24f : h, clearance - .12f);
            add({a, corner, s.level, s.level, height, .09f, guard ? Finish::metal : finish,
                 guard ? iron : tint});
            if (framed) {
                const auto post = s.at(opening, front);
                add({post, a, s.level, s.level, std::max(height + .12f, 1.18f), .11f,
                     old ? Finish::cladding : Finish::blockwork, old ? cedar : ash});
            }
            const float x = sign * (edge - .12f);
            const float room = edge - (side < 0 ? -b.base.left : b.base.right);
            const float depth = room > .86f && (s.garden || s.peak > .7f)
                                    ? std::min(s.rear(x) - .55f, b.base.back)
                                    : b.base.front - .42f;
            if (depth > front + .55f && owns(s, s.at(x, front)) && owns(s, s.at(x, depth)) &&
                owns(s, s.at(x, (front + depth) / 2)) &&
                (s.peak > .5f || s.garden || b.variation(salt + 2) < .42f)) {
                add({s.at(x, front + .09f), s.at(x, depth), s.level, s.level, guard ? height : height * .8f,
                     .09f,
                     guard          ? Finish::metal
                     : s.peak > .7f ? Finish::masonry
                                    : Finish::blockwork,
                     guard          ? iron
                     : s.peak > .7f ? granite
                                    : sand});
            }
            if (!s.landing) continue;
            // Small returns flank the surveyed opening from the landing to the private steps.
            const float outside = width / 2 + guard_offset + guard_half;
            const auto outer = s.at(opening + .1f * sign, outside - s.clearance);
            const auto inner = s.at(opening + .1f * sign, Site::strip);
            const float low = field.ground(outer.x, outer.y), high = field.sample(inner.x, inner.y).height;
            if (std::abs(high - low) < 1.2f)
                add({outer, inner, low, high, .36f + .29f * b.variation(salt + 3), .087f, Finish::masonry,
                     granite});
        }
    }

    bool at_gate(Vector2 p) const {
        for (auto index : plan.near(p)) {
            const auto& s = plan.sites[index];
            const auto q = s.local(p);
            if (q.y < Site::strip && q.y >= -s.clearance - .4f &&
                std::abs(q.x - s.gate.x) <= s.gate.width / 2 + .95f)
                return true;
        }
        return false;
    }

    void flights(const streets::Stairway& stair, terrain::Seed seed) const {
        const float w = stair.width / 2;
        for (int side : {-1, 1}) {
            const float sign = static_cast<float>(side);
            const float offset = sign * (w + guard_offset);
            const auto point = [&](float t) { return stair.at(t, offset); };
            for (int i = 0; i < stair.flights; ++i) {
                const auto a = stair.begin(i), b = stair.end(i);
                const auto p = stair.at((a + b) / 2, sign * (w + 1.6f));
                const float bank = field.sample(p.x, p.y).height - stair.height((a + b) / 2);
                const float v = streets::variation(seed + 83, point(a));
                const bool guard = bank < -.23f || (side > 0 && bank < .25f && v < .81f);
                const bool high = bank > .18f || (side < 0 && v > .34f);
                const float h = guard ? .94f : high ? .86f + .42f * v : .26f + .21f * v;
                const bool plaster = high && v > .64f;
                const auto edge = [&](float from, float to) {
                    add({point(from), point(to), stair.height(from), stair.height(to), h, guard_half,
                         guard     ? Finish::metal
                         : plaster ? Finish::rendered
                                   : Finish::masonry,
                         guard     ? iron
                         : plaster ? lime
                                   : granite});
                };
                if (i == 0 && !at_gate(point(-.55f))) edge(-.85f, a);
                edge(a, b);
                if (i + 1 == stair.flights) {
                    if (!at_gate(point(b + .55f))) edge(b, b + .85f);
                } else {
                    const float end = stair.begin(i + 1);
                    if (!at_gate(point((b + end) / 2))) edge(b, end);
                }
            }
        }
    }
};
} // namespace

void enclose(Layout& layout, const terrain::Field& field, const streets::District& district,
             terrain::Seed seed) {
    const auto& plan = *field.development();
    layout.bins.resize(plan.bins.size());
    Streetscape town{field, plan, layout, {}};
    if (!district.stairs.empty()) {
        const auto& stair = *std::ranges::max_element(district.stairs, {}, &streets::Stairway::run);
        for (auto p : {stair.at(stair.run() + 1), stair.at(.45f * stair.run())})
            town.views.push_back({p, field.ground(p.x, p.y) + tuning::eye});
    }
    for (Id i = 0; i < plan.sites.size(); ++i) {
        const auto& site = plan.sites[i];
        town.yard(site, layout.lots[i], district.graph.edges[site.edge].design.width);
    }
    for (const auto& stair : district.stairs) town.flights(stair, seed);
}
} // namespace buildings
