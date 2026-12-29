#include "vegetation.hpp"
#include "exploration.hpp"

namespace vegetation {
namespace {
using buildings::Family;
using roads::Id;
using streets::variation;
using terrain::Seed;

parcels::Quad bounds(Vector2 p, float r) {
    Vector2 e{r, r};
    return {p - e, p - e, p + e, p + e};
}
Vector2 horizontal(Vector3 p) {
    return {p.x, p.z};
}
float squared(float x) { return x * x; }
float distance_squared(Vector2 p, Vector2 a, Vector2 b) {
    const auto d = b - a;
    const float t = Vector2DotProduct(p - a, d) / std::max(1e-8f, Vector2LengthSqr(d));
    return Vector2DistanceSqr(p, a + d * std::clamp(t, 0.f, 1.f));
}

struct Chord {
    Vector2 a, b;
    float half;
    roads::Class kind;
};
struct Bin {
    std::vector<Chord> roads;
    std::vector<Id> supports, wires, neighbors, sites, walls;
};

// Project occupied wall sections into a continuous horizontal fan. Only
// openings between buildings need a clear line at the selected elevation.
struct Fan {
    roads::Point origin;
    float run, slope, left, right;
    bool skyline{};
    struct Interval {
        float low, high;
    };
    std::vector<Interval> gaps;
    Fan(roads::Point eye, float z, float y)
        : origin(eye), run(eye.xz.y - z), slope((y - eye.height) / run), left((-200 - eye.xz.x) / run),
          right((200 - eye.xz.x) / run), gaps{{left, right}} {}

    void mask(const parcels::Quad& corners, float bottom, float top) {
        float low = right, high = left;
        for (Id i = 0; i < 4; i++) {
            const auto a = corners[i] - origin.xz, b = corners[(i + 1) % 4] - origin.xz;
            const auto sample = [&](Vector2 v) {
                if (-v.y < .1f || -v.y > run) return;
                const float y = origin.height - slope * v.y;
                if (y < bottom - .001f || y > top + .001f) return;
                const float t = -v.x / v.y;
                low = std::min(low, t);
                high = std::max(high, t);
            };
            sample(a);
            const float dy = slope * (a.y - b.y);
            if (std::abs(dy) > .0001f)
                for (float y : {bottom, top}) {
                    const float t = (y - origin.height + slope * a.y) / dy;
                    if (t > 0 && t < 1) sample(Vector2Lerp(a, b, t));
                }
        }
        if (low >= high) return;
        for (Id i = gaps.size(); i > 0; --i) {
            auto& g = gaps[i - 1];
            if (low >= g.high || high <= g.low) continue;
            const float end = g.high;
            g.high = std::min(g.high, low);
            if (g.high <= g.low) {
                g = gaps.back();
                gaps.pop_back();
            }
            if (end > high) gaps.push_back({high, end});
        }
    }
    bool blocks(const Plant& p) const {
        const float dz = origin.xz.y - p.base.y;
        const float r = p.spread + .13f;
        if (dz < -r || dz > run + r) return false;
        const float x = p.base.x - origin.xz.x;
        if (x < left * dz - r * (1 + std::abs(left)) || x > right * dz + r * (1 + std::abs(right)))
            return false;
        // Limit the angular size of any single foreground crown, even
        // above a nearby roof hiding the lower part of the fan.
        if (dz > 0 && p.tree() && x * x + dz * dz < 10 * r * r && p.ground + p.height > origin.height)
            return true;
        // Leave an upward band of sky above the city, including gaps
        // over buildings that already mask the lower slopes.
        if (skyline && p.ground + p.height * 1.08f > origin.height) {
            const float distance = std::sqrt(x * x + dz * dz);
            if (p.ground <= origin.height + .31f * (distance + r) &&
                p.ground + 1.08f * p.height >= origin.height + .24f * (distance - r))
                return true;
        }
        const float h = origin.height + slope * dz - p.ground;
        const float margin = r * std::abs(slope) + .06f;
        if (h + margin < 0 || h - margin > 1.08f * p.height) return false;
        // Looking under the first fork only the stem needs room.
        const float width = p.tree() && h + margin < p.height * (p.kind == Kind::spire ? .15f : .21f)
                                ? .044f * p.height + .10f
                                : r;
        const auto touches = [&](Interval g) {
            return x >= g.low * dz - width * std::sqrt(1 + g.low * g.low) &&
                   x <= g.high * dz + width * std::sqrt(1 + g.high * g.high);
        };
        return (dz * dz + x * x < (15 + r) * (15 + r) && touches({left, right})) ||
               std::ranges::any_of(gaps, touches);
    }
};
struct Planner {
    const terrain::Field& field;
    const parcels::Plan& plan;
    const buildings::Layout& town;
    Seed seed;
    Planting result;
    std::vector<Bin> bins;
    std::vector<Fan> views;
    Vector2 access{};
    float avenue{};

    Planner(const terrain::Field& f, const streets::District& district, Seed key)
        : field(f), plan(*f.development()), town(*f.architecture()), seed(key), bins(plan.bins.size()) {
        result.bins.resize(bins.size());
        result.plants.reserve(12000);
        const auto hill = terrain::coast.terraces.front();
        auto protect = [&](Vector2 p, bool city, bool sea) {
            const roads::Point eye{p, f.ground(p.x, p.y) + tuning::eye};
            auto add = [&](float z, float target) {
                auto& fan = views.emplace_back(eye, z, target);
                for (Id i = 0; i < town.lots.size(); i++) {
                    const auto& site = plan.sites[i];
                    const auto& b = town.lots[i];
                    if (b.view_gap) continue;
                    fan.mask(b.base.expand(-.12f).corners(site), site.level + .08f,
                             site.level + b.first - .08f);
                    if (b.floors > 1)
                        fan.mask(b.upper.expand(-.12f).corners(site), site.level + b.first + .04f,
                                 site.level + b.deck() - .12f);
                }
            };
            if (city) {
                add(-165, terrain::coast.plain);
                views.back().skyline = true;
                add(-165, terrain::coast.plain + 18);
            }
            if (sea) {
                add(-420, 0);
                add(-630, 32);
            }
        };
        protect(hill.center, true, true);
        protect(hill.center - Vector2{0, hill.radius}, true, true);
        protect(town.lookout, false, true);
        if (!district.stairs.empty()) {
            const auto& s = *std::ranges::max_element(district.stairs, {}, &streets::Stairway::run);
            protect(s.at(s.run() + 1), true, true);
            protect(s.at(s.run() * .45f), false, true);
            protect(s.at(s.begin(s.flights / 2) - s.landing / 2), true, true);
        }
        const auto& graph = district.graph;
        access = std::ranges::min_element(graph.nodes, {}, [&](const auto& n) {
                     return Vector2Distance(n.site.xz, hill.center);
                 })->site.xz;
        for (const auto& e : graph.edges) {
            if (e.kind == roads::Class::tram) avenue = e.line.front().xz.y;
            const float half = e.design.width * .5f;
            for (Id i = 1; i < e.line.size(); ++i) {
                const auto a = e.line[i - 1].xz, b = e.line[i].xz;
                plan.visit(bounds((a + b) * .5f, half + 6 + Vector2Distance(a, b) * .5f),
                           [&](Id k) { bins[k].roads.push_back({a, b, half, e.kind}); });
            }
        }
        // Expanded bounds let each candidate consult just its own cell.
        const auto index = [&](Id i, Vector2 a, Vector2 b, float pad, auto member) {
            const auto lo = Vector2Min(a, b) - Vector2{pad, pad}, hi = Vector2Max(a, b) + Vector2{pad, pad};
            plan.visit({lo, lo, hi, hi}, [&](Id k) { (bins[k].*member).push_back(i); });
        };
        for (Id i = 0; i < plan.sites.size(); ++i) {
            auto& s = plan.sites[i];
            const parcels::Bounds box(s.shape());
            index(i, box.low, box.high, 8 + s.clearance, &Bin::sites);
        }
        for (Id i = 0; i < town.boundaries.size(); ++i) {
            const auto& w = town.boundaries[i];
            index(i, w.a, w.b, 7, &Bin::walls);
        }
        for (Id i = 0; i < town.utilities.supports.size(); ++i) {
            const auto& s = town.utilities.supports[i];
            index(i, s.base, s.base, 12, &Bin::supports);
        }
        for (Id i = 0; i < town.utilities.spans.size(); ++i) {
            const auto& w = town.utilities.spans[i];
            index(i, horizontal(w.a), horizontal(w.b), 7, &Bin::wires);
        }
    }

    bool frames(const Plant& p) const {
        return std::ranges::none_of(views, [&](const Fan& v) { return v.blocks(p); });
    }

    bool equipment(const Plant& p, const Bin& bin) const {
        const float top = p.ground + p.height * 1.08f;
        for (auto id : bin.supports) {
            const auto& s = town.utilities.supports[id];
            const float d = Vector2Distance(p.base, s.base);
            if (s.kind == infrastructure::Kind::mirror && p.height > .63f && d < p.spread + 5.6f)
                return false;
            const float reach = s.kind == infrastructure::Kind::mast ? 2.36f : 1.55f;
            if (d <
                p.spread + .19f +
                    (top > s.ground + 2 ? s.kind == infrastructure::Kind::mirror ? .82f : reach : s.radius))
                return false;
        }
        for (auto id : bin.wires) {
            const auto& w = town.utilities.spans[id];
            if (distance_squared(p.base, horizontal(w.a), horizontal(w.b)) > squared(p.spread + .32f))
                continue;
            auto last = w.a;
            for (int i = 1; i <= w.segments; ++i) {
                const auto q = w.point(static_cast<float>(i) / static_cast<float>(w.segments));
                if (top + .23f >= std::min(q.y, last.y) && p.ground - .23f <= std::max(q.y, last.y) &&
                    distance_squared(p.base, horizontal(last), horizontal(q)) < squared(p.spread + .21f + w.radius))
                    return false;
                last = q;
            }
        }
        return true;
    }

    bool room(const Plant& p, const Bin& bin, Id owner) const {
        const float top = p.ground + 1.08f * p.height;
        const float foot = p.tree() ? p.radius() + .67f : p.kind == Kind::pot ? p.spread * .7f : .04f;
        for (auto id : bin.sites) {
            const auto& s = plan.sites[id];
            const auto q = s.local(p.base);
            const auto& building = town.lots[id];
            const float reach = p.spread + 1;
            if (std::abs(q.x) > s.width * .5f + reach || q.y < -s.clearance - reach ||
                q.y > s.depth + std::abs(s.skew) + reach)
                continue;
            const bool inside = std::abs(q.x) < s.width / 2 + foot && q.y > -foot && q.y < s.rear(q.x) + foot;
            if (inside && id != owner) return false;
            if (q.y >= -s.clearance - reach &&
                q.y < std::max(s.gate.run + .55f, building.base.front) + foot) {
                const float path = std::abs(q.x - s.gate.x) - s.gate.width * .5f;
                if (path <
                    std::max(foot, p.tree() && p.ground + .24f * p.height > s.level + 2.2f ? .3f : p.spread))
                    return false;
                if (s.use <= parcels::Use::mixed && q.y < .4f && std::abs(q.x) < s.width / 2 + foot)
                    return false;
            }
            if (building.view_gap && p.height > .7f) return false;
            bool hit = false;
            building.solids([&](buildings::Rect rect, float low, float high) {
                if (top < s.level + low - .14f || p.ground > s.level + high + .18f) return;
                // Include projecting equipment on side and rear walls.
                const float border = low < building.first && q.y >= building.base.front ? .35f : .13f;
                if (Vector2Distance(q, Vector2Clamp(q, {rect.left, rect.front}, {rect.right, rect.back})) <
                    p.spread + border)
                    hit = true;
            });
            if (hit) return false;
            if (id != owner && q.y > 0 && s.level > p.ground && std::abs(q.x) < s.width * .5f + p.spread &&
                q.y < s.rear(q.x) + 1.2f * p.spread)
                return false;
        }
        for (auto id : bin.walls) {
            const auto& w = town.boundaries[id];
            const float d = distance_squared(p.base, w.a, w.b);
            if (d < squared(foot + w.half)) return false;
            if (d < squared(p.spread + w.half + (w.mailbox ? .15f : 0.f)) &&
                p.ground + (p.tree() ? .20f * p.height : 0) < std::max(w.low, w.high) + w.height &&
                top > std::min(w.low, w.high))
                return false;
        }
        return true;
    }

    bool fit(Plant p, Id owner = roads::missing) {
        const auto at = p.base;
        const auto grid = field.grid();
        if (std::abs(at.x) > grid.half_x() - 1.6f || at.y > grid.half_z() - 1.6f ||
            at.y < avenue + 8.25f + p.spread)
            return false;
        auto& bin = bins[static_cast<Id>(plan.bin(at))];
        const auto hill = terrain::coast.terraces.front();
        if (distance_squared(at, hill.center, town.lookout) < squared(p.spread + 1) ||
            distance_squared(at, hill.center, access) < squared(p.spread + 1))
            return false;
        for (auto i : bin.neighbors) {
            const auto& other = result.plants[i];
            float gap = (other.spread + p.spread) * .49f;
            if (p.tree() && other.tree()) gap = std::max(1.65f, (p.spread + other.spread) * .62f);
            if (!p.tree() && other.tree()) gap = other.radius() + p.spread * .58f;
            if (Vector2DistanceSqr(at, other.base) < squared(gap)) return false;
        }
        p.ground = field.ground(at.x, at.y);
        if (!frames(p)) return false;
        const auto* pad = plan.platform(at);
        if (pad && (owner == roads::missing || pad != &plan.sites[owner])) return false;
        if (!pad && std::abs(p.ground - field.sample(at.x, at.y).height) > .001f) return false;
        const float r = p.tree() ? p.radius() * 1.5f : p.kind == Kind::pot ? p.spread * .7f : .045f;
        if (!pad && p.kind == Kind::pot) return false;
        if (pad) {
            const auto q = pad->local(at);
            if (std::abs(q.x) > pad->width / 2 - r - .4f || q.y < .4f + r ||
                q.y > pad->rear(q.x) - .4f - 1.3f * r || std::abs(p.ground - pad->level) > .001f ||
                (p.tree() && q.y < 1.10f))
                return false;
        }
        for (const auto& c : bin.roads) {
            const float d = distance_squared(at, c.a, c.b);
            const float margin = c.kind == roads::Class::stair ? .72f : .29f;
            if (d < squared(c.half + r + margin) ||
                (d < squared(c.half + p.spread + .12f) &&
                 (!p.tree() || p.height < 8.5f || !streets::pedestrian(c.kind))))
                return false;
        }
        if (!room(p, bin, owner) || !equipment(p, bin)) return false;
        if (!pad && p.tree()) {
            for (float x : {-r, 0.f, r})
                for (float z : {-r, 0.f, r}) {
                    const auto sample = field.sample(at.x + x, at.y + z);
                    if (std::abs(field.ground(at.x + x, at.y + z) - sample.height) > .001f ||
                        sample.grade() > .67f || std::abs(sample.height - p.ground) > r * .93f)
                        return false;
                }
        }
        const auto id = result.plants.size();
        result.plants.push_back(p);
        if (p.kind != Kind::herb)
            plan.visit(bounds(at, 4 + p.spread), [&](Id k) { bins[k].neighbors.push_back(id); });
        if (p.tree()) plan.visit(bounds(at, p.radius() + .36f), [&](Id k) { result.bins[k].push_back(id); });
        return true;
    }

    Plant offer(unsigned label, Vector2 p, Kind kind, float h, float w) const {
        return {(std::uint64_t(seed) << 32) | (label * 2654435761u), p, 0, h, w, kind};
    }
    void gardens() {
        for (Id i = 0; i < plan.sites.size(); ++i) {
            const auto& s = plan.sites[i];
            const auto& b = town.lots[i];
            if (b.view_gap || (b.business() && b.family != Family::apartment)) continue;
            const bool old = b.family == Family::old_house || b.family == Family::hillside;
            if (b.variation(605) > (old ? .95f : .77f)) continue;
            const auto label = static_cast<unsigned>((s.id >> 32) * 8192 + (s.id & 0xffff) * 32);
            const auto kind = b.variation(612) < .4f ? Kind::deciduous : old ? Kind::pine : Kind::spire;
            const float side = b.variation(607) < .5f ? -1.f : 1.f;
            bool tree = false;
            if (s.garden) {
                const auto& g = *s.garden;
                const auto p = (g[0] + g[2]) * .5f;
                const float h = 3.1f + 2.7f * b.variation(610);
                tree = fit(offer(label, p, kind, h, h * .35f), i);
                fit(offer(label + 1, Vector2Lerp(g[0], g[3], .65f) + s.tangent * .42f, Kind::shrub, .93f,
                          .68f),
                    i);
            }
            for (unsigned k = 0; k < 2; k++) {
                const float x = (k ? -side : side) * (s.width * .5f - .92f);
                const float h = 2.1f + b.variation(613 + k) * 1.6f;
                if (!tree && (old || b.variation(614) < .78f))
                    tree = fit(offer(label + 2 + k, s.at(x, 1.15f), kind, h, h * .26f), i);
                if (!tree && old)
                    tree = fit(offer(label + 16 + k, s.at(x, s.rear(x) - 1.12f), kind, h, h * .29f), i);
                const bool clipped = b.variation(620 + k) < (old ? .56f : .38f);
                const float trim = b.variation(660 + k);
                for (unsigned n = 0; n < 5; ++n) {
                    const float offset = .88f + (.53f + .14f * trim) * static_cast<float>(n);
                    const auto p = s.at((k ? -side : side) * (s.width * .5f - offset), 1.09f);
                    if ((!clipped && n > 1) || offset > s.width * .48f) break;
                    const float v = b.variation(631 + n + 5 * k);
                    fit(offer(label + 4 + k * 5 + n, p, clipped ? Kind::hedge : Kind::shrub,
                              clipped ? .88f + .46f * trim + .23f * v : .83f + .64f * v, .36f + .09f * v),
                        i);
                }
                if (b.variation(646 + k) < .81f) {
                    const float sign = k ? -side : side;
                    for (unsigned j = 0; j < 3; j++) {
                        const auto p =
                            s.at(sign * (s.width * .5f - .64f - .72f * static_cast<float>(j)), -.77f);
                        const float h2 = .64f + .85f * b.variation(655 + j + k);
                        if (j == 0 && !tree && old) tree = fit(offer(label + 24 + k, p, kind, h, .74f), i);
                        fit(offer(label + 18 + 3 * k + j, p, clipped ? Kind::hedge : Kind::shrub,
                                  clipped ? .78f + .32f * b.variation(662 + k) + .25f * h2 : h2, .56f),
                            i);
                    }
                }
                if (b.variation(645 + k) < .53f)
                    fit(offer(label + 14 + k,
                              s.at(s.gate.x + (k ? -side : side) * (s.gate.width * .5f + .31f),
                                   b.base.front - .67f),
                              Kind::pot, .51f + .38f * b.variation(650 + k), .23f),
                        i);
            }
        }
    }
    void banks(const streets::District& district) {
        // No fixed side. Plant the outside of a subset of flights, letting
        // access, guards and the viewing fans trim the larger offers.
        for (Id i = 0; i < district.stairs.size(); ++i) {
            const auto& s = district.stairs[i];
            const unsigned start = 0x10000000u + static_cast<unsigned>(i) * 4096;
            // An uphill shoulder can carry a crown above the approach,
            // behind the view down the steps.
            const float top = s.run() + streets::Stairway::pad;
            if (s.flights >= 3) {
                const float side = variation(seed + 715, s.at(top)) > .5f ? 1.f : -1.f;
                for (float dx : {side, -side}) {
                    const auto point = s.at(top + 1.4f, dx * 3.85f);
                    if (fit(offer(start + 2047, point, Kind::deciduous, 8.75f, 2.45f))) break;
                }
            }
            for (int j = 0; j < s.flights; j++) {
                const float along = std::lerp(s.begin(j), s.end(j), .46f);
                const auto p = s.at(along);
                const auto label = start + 2048 + static_cast<unsigned>(j);
                const auto kind = variation(seed + 714, p) < .46f ? Kind::deciduous : Kind::broadleaf;
                const float side = variation(seed + 715, p) < .5f ? -1.f : 1.f;
                const float h = 4.2f + variation(seed + 713, p) * 4;
                for (float dx : {side, -side}) {
                    if (fit(offer(label, s.at(along, dx * 4.25f), kind, h, h * .36f)) ||
                        fit(offer(label, s.at(along, dx * 3.92f), kind, 5.6f, 1.76f)) ||
                        fit(offer(label, s.at(along, dx * 3.23f), kind, 4.1f, 1.34f)) ||
                        fit(offer(label, s.at(along, dx * 5.53f), kind, 5.9f, 1.87f)))
                        break;
                }
            }
            for (unsigned k = 0; static_cast<float>(k) * 1.25f < top; ++k) {
                const float along = 1.25f * static_cast<float>(k);
                const auto p = s.at(along);
                const float side = variation(seed + 715, p) < .5f ? -1.f : 1.f;
                const auto label = start + k * 8;
                const float group = terrain::noise(seed + 716, p.x / 9, p.y / 9);
                if (group > -.49f) {
                    const float h = .84f + variation(seed + 712, p) * 1.22f;
                    if (!fit(offer(label + 1, s.at(along, side * (2.52f + .32f * h)), Kind::shrub, h,
                                   h * .73f)))
                        fit(offer(label + 1, s.at(along, -side * 2.77f), Kind::shrub, h * .62f, .72f));
                    if (group > -.12f)
                        fit(offer(label + 6, s.at(along, side * 2.54f), Kind::shrub, h * .53f, .52f));
                }
                for (unsigned j = 0; j < 4; j++) {
                    const float edge = (j < 2 ? side : -side) * (1.86f + variation(seed + 717 + j, p) * .33f);
                    fit(offer(label + 2 + j, s.at(along + static_cast<float>(j % 2) * .49f, edge), Kind::herb,
                              .18f + .38f * variation(seed + 751 + j, p), .29f));
                }
            }
        }
    }

    void rim() {
        // Let the side of a terrace frame the view, even on an otherwise open slope.
        for (int side : {-1, 1}) {
            const auto key = 0x50000000u + (side > 0 ? 16u : 0u);
            for (unsigned i = 0; i < 12; i++) {
                const float z = static_cast<float>(i) - 4;
                const auto point = town.lookout + Vector2{static_cast<float>(side) * (10.5f - .42f * z), z};
                const float h = variation(seed + 790, point) * 3 + 6.6f;
                if (fit(offer(key + i, point, side > 0 ? Kind::pine : Kind::deciduous, h, h * .36f))) break;
            }
        }
    }
    void slopes() {
        const auto g = field.grid();
        for (unsigned pass = 0; pass < 2; ++pass) {
            const float stride = pass ? 4.8f : 5.55f;
            unsigned label = pass ? 0x30000000u : 0x20000000u;
            for (float z = avenue + 10; z < g.half_z(); z += stride)
                for (float x = -g.half_x(); x < g.half_x(); x += stride) {
                    const Vector2 cell{x, z};
                    const auto p = cell + Vector2{variation(seed + 731 + pass, cell),
                                                  variation(seed + 733 + pass, cell)} *
                                              stride;
                    label += 16;
                    const auto x_cell = static_cast<int>(p.x + g.half_x());
                    const auto z_cell = static_cast<int>(p.y + g.half_z());
                    if (!g.contains(p.x, p.y) || x_cell >= g.nx || z_cell >= g.nz) continue;
                    const auto sample = field.sample(p.x, p.y);
                    const auto& land = plan.map.at(x_cell, z_cell);
                    const bool remote = land.kind == parcels::Land::remote;
                    const float patch = terrain::noise(seed + 728, p.x * .026f, p.y * .026f);
                    const float small = terrain::noise(seed + 729, p.x * .084f, p.y * .084f);
                    const float density = .32f + .69f * patch + .32f * small + (remote ? .34f : 0.f) +
                                          std::min(sample.height * .005f, .22f) + .21f * sample.grade();
                    if (!pass) {
                        const auto chance = variation(seed + 736, p);
                        if (chance > density || (p.y < -119 && chance > .085f)) continue;
                        const float species =
                            variation(seed + 739, p) + .38f * terrain::noise(seed + 740, p.x / 34, p.y / 34);
                        const auto kind = species < .16f   ? Kind::pine
                                          : species < .41f ? Kind::deciduous
                                          : species > .97f ? Kind::spire
                                                           : Kind::broadleaf;
                        const float h = (5.4f + 5.9f * variation(seed + 737, p)) * (remote ? 1.12f : 1.f);
                        const float w = h * ((kind == Kind::spire       ? .15f
                                              : kind == Kind::deciduous ? .42f
                                                                        : .33f) +
                                             .11f * variation(seed + 738, p));
                        if (!fit(offer(label, p, kind, h, w)) && chance < .59f)
                            fit(offer(label, p, kind, h * .54f, w * .46f));
                    } else {
                        if (variation(seed + 741, p) > density * .52f + .075f || p.y < -155) continue;
                        const float size = .61f + variation(seed + 742, p) * 1.32f;
                        for (unsigned k = 0; k < 3; ++k) {
                            const auto q = p + Vector2{variation(seed + 743 + k, p) - .5f,
                                                       variation(seed + 747 + k, p) - .5f} *
                                                   3;
                            const float h = size * (.5f + .57f * variation(seed + 755, q));
                            fit(offer(label + k, q, Kind::shrub, h, h * .94f));
                        }
                    }
                }
        }
    }
    // Low broken drifts in the clearings above the houses. Run this
    // last so ground cover never displaces a tree or an entrance plant.
    void clearings() {
        const auto hill = terrain::coast.terraces.front();
        const float reach = hill.radius + 22;
        unsigned label = 0x60000000u;
        for (float z = -reach; z < reach; z += 2.2f)
            for (float x = -reach; x < reach; x += 2.2f) {
                const auto cell = hill.center + Vector2{x, z};
                label += 8;
                if (x * x + z * z > reach * reach || x * x + z * z < 16) continue;
                const float cover = terrain::noise(seed + 810, cell.x / 7, cell.y / 8);
                if (variation(seed + 811, cell) > .70f + .48f * cover) continue;
                for (unsigned j = 0; j < 6; ++j) {
                    const auto p = cell + Vector2{variation(seed + 812 + j, cell) - .5f,
                                                  variation(seed + 818 + j, cell) - .5f} * 2.6f;
                    const float h = .17f + .34f * variation(seed + 825, p);
                    const bool bush = j < 2 && cover > -.32f;
                    if (bush && fit(offer(label + j, p, Kind::shrub, h + .19f, .65f))) continue;
                    if (!fit(offer(label + j, p, Kind::herb, .76f * h, .32f)) && cover > -.3f)
                        fit(offer(label + j, p, Kind::herb, .08f + .18f * h, .14f));
                }
            }
    }
    void verges(const roads::Graph& graph) {
        for (Id e = 0; e < graph.edges.size(); ++e) {
            const auto& road = graph.edges[e];
            if (road.kind == roads::Class::tram || road.kind == roads::Class::stair) continue;
            for (Id i = 1; i < road.line.size(); i += 3) {
                const auto a = road.line[i].xz;
                if (a.y < -144 || variation(seed + 758, a) > .56f) continue;
                const auto dir = Vector2Normalize(a - road.line[i - 1].xz);
                const auto side = Vector2{-dir.y, dir.x} * (variation(seed + 759, a) < .5f ? -1.f : 1.f);
                const unsigned key = 0x40000000u + static_cast<unsigned>(e * 65536 + i * 8);
                for (unsigned j = 0; j < 4; ++j) {
                    const auto p =
                        a + side * (road.design.width * .5f + .35f + .62f * variation(seed + 760 + j, a)) +
                        dir * (1.9f * variation(seed + 764 + j, a));
                    fit(offer(key + j, p, Kind::herb, .13f + .36f * variation(seed + 771, p), .22f));
                }
                if (variation(seed + 772, a) < .44f) {
                    fit(offer(key + 4, a + side * (road.design.width * .5f + 1.23f), Kind::shrub,
                              .53f + .65f * variation(seed + 773, a), .75f));
                }
            }
        }
    }
};
} // namespace

Planting place(const terrain::Field& field, const streets::District& district, Seed seed) {
    Planner planner(field, district, seed);
    planner.gardens();
    planner.banks(district);
    planner.rim();
    planner.slopes();
    planner.verges(district.graph);
    planner.clearings();
    return std::move(planner.result);
}
} // namespace vegetation
